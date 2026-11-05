#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <iterator>
#include "src/runtime/SessionTag.h"

// ---- build knobs ----------------------------------------------------------
#define ARCTIC_LOGGING     0   // 1 = debug, 0 = silent release
#define ARCTIC_SCRUB_PE    1   // scrub MZ/stub/Rich/timestamp after attach
#define ARCTIC_LAUNDER_TID 1   // hide thread start address from the module

extern std::atomic<bool> gArcticStopRequested;
bool RunArcticInternal(HMODULE instance);

namespace {

std::atomic<bool> gStop{ false };
HANDLE gThread = nullptr;

// ---- helpers --------------------------------------------------------------

bool EqualsNoCase(const wchar_t* a, const wchar_t* b) {
    return CompareStringOrdinal(a, -1, b, -1, TRUE) == CSTR_EQUAL;
}

const wchar_t* LastPathComponent(const wchar_t* path) {
    const wchar_t* last = nullptr;
    for (const wchar_t* p = path; *p; ++p) if (*p == L'\\') last = p;
    return last;
}

// True only for the CS2 host. Module presence survives a renamed exe.
bool IsHostProcess() {
    if (GetModuleHandleW(L"client.dll") && GetModuleHandleW(L"tier0.dll"))
        return true;

    wchar_t path[1024];
    const DWORD len = GetModuleFileNameW(nullptr, path, DWORD(std::size(path)));
    if (!len || len >= DWORD(std::size(path))) return false;
    const wchar_t* name = LastPathComponent(path);
    return name && EqualsNoCase(name + 1, L"cs2.exe");
}

#if ARCTIC_LOGGING
void Log(const char* fmt, ...) {
    char buf[512];
    va_list a; va_start(a, fmt);
    const int n = _vsnprintf_s(buf, sizeof buf, _TRUNCATE, fmt, a);
    va_end(a);
    if (n <= 0) return;

    static wchar_t path[MAX_PATH];
    static bool resolved = false;
    if (!resolved) {
        wchar_t dir[MAX_PATH];
        const DWORD dlen = GetTempPathW(MAX_PATH, dir);
        if (!dlen || dlen > std::size(path) - std::size(L"cl00000000.tmp")) return;
        std::wmemcpy(path, dir, dlen);
        SessionName(path + dlen, std::size(path) - dlen, L"cl", L".tmp");
        resolved = true;
    }

    HANDLE f = CreateFileW(path, FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD w;
    WriteFile(f, buf, DWORD(n), &w, nullptr);   // append-data handles EOF
    CloseHandle(f);
}
#else
#define Log(...) ((void)0)
#endif

    void ScrubHeaders(HMODULE mod) {
    if (!mod) return;
    auto* base = reinterpret_cast<unsigned char*>(mod);
    auto* dos  = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return;
    const SIZE_T lfanew = static_cast<SIZE_T>(dos->e_lfanew);
    if (lfanew <= 0x40 || lfanew > 0x1000) return;

    // Cover the NT headers too; the timestamp write sits past lfanew.
    const SIZE_T span = lfanew + sizeof(IMAGE_NT_HEADERS);
    DWORD old = 0;
    if (!VirtualProtect(base, span, PAGE_READWRITE, &old)) return;

    const WORD keep = *reinterpret_cast<WORD*>(base + 0x3C);
    SecureZeroMemory(base, 0x3C);
    *reinterpret_cast<WORD*>(base + 0x3C) = keep;

    for (SIZE_T i = 0x40; i + 8 <= lfanew; ++i) {
        if (*reinterpret_cast<const DWORD*>(base + i) == 0x68636952) { // 'Rich'
            // Includes the marker and its key, not just the DanS block.
            SecureZeroMemory(base + 0x40, (i + 8) - 0x40);
            break;
        }
    }

    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + lfanew);
    if (nt->Signature == IMAGE_NT_SIGNATURE) nt->FileHeader.TimeDateStamp = 0;

    DWORD ignored = 0;
    VirtualProtect(base, span, old, &ignored);
}

// Allocate a jmp thunk so NtQueryInformationThread reports a heap address
// instead of an RVA inside our image. Flip to RX to avoid an RWX page.
void* MakeStartThunk(LPTHREAD_START_ROUTINE target) {
    auto* p = static_cast<unsigned char*>(
        VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!p) return nullptr;
#if defined(_M_X64)
    p[0] = 0xFF; p[1] = 0x25;
    *reinterpret_cast<DWORD*>(p + 2) = 0;                       // jmp [rip+0]
    *reinterpret_cast<void**>(p + 6) = reinterpret_cast<void*>(target);
#else
    p[0] = 0xE9;
    *reinterpret_cast<DWORD*>(p + 1) = DWORD(
        reinterpret_cast<unsigned char*>(target) - (p + 5));
#endif
    DWORD old;
    if (VirtualProtect(p, 4096, PAGE_EXECUTE_READ, &old)) return p;
    VirtualFree(p, 0, MEM_RELEASE);
    return nullptr;
}

// ---- overlay --------------------------------------------------------------

DWORD WINAPI OverlayThread(LPVOID module) {
    Log("overlay start pid=%lu\r\n", GetCurrentProcessId());
#if ARCTIC_SCRUB_PE
    ScrubHeaders(static_cast<HMODULE>(module));
#endif
    volatile DWORD code = 0;
    __try {
        RunArcticInternal(static_cast<HMODULE>(module));
        Log("overlay returned\r\n");
    }
    __except (code = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {
        Log("overlay crashed code=0x%08lX\r\n", code);
    }
    return 0;
}

} // namespace

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);       // no further callbacks
        if (!IsHostProcess()) return FALSE;      // unload on foreign hosts
        gStop.store(false, std::memory_order_relaxed);
        gArcticStopRequested.store(false, std::memory_order_relaxed);

        LPTHREAD_START_ROUTINE start = &OverlayThread;
#if ARCTIC_LAUNDER_TID
        if (void* thunk = MakeStartThunk(start))
            start = reinterpret_cast<LPTHREAD_START_ROUTINE>(thunk);
#endif
        gThread = CreateThread(nullptr, 0, start, module, 0, nullptr);
        return gThread != nullptr;
    }

    if (reason == DLL_PROCESS_DETACH) {
        gStop.store(true, std::memory_order_release);
        gArcticStopRequested.store(true, std::memory_order_release);
        if (!gThread) return TRUE;
        if (GetThreadId(gThread) != GetCurrentThreadId() &&
            WaitForSingleObject(gThread, 0) != WAIT_OBJECT_0) {
            // Process exit (reserved != nullptr) runs under loader lock with the
            // thread possibly mid-LoadLibrary; keep the wait short there.
            WaitForSingleObject(gThread, reserved ? 250u : 2000u);
        }
        CloseHandle(gThread);
        gThread = nullptr;
    }
    return TRUE;
}