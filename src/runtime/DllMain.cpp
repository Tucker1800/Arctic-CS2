#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <iterator>
#include "src/runtime/SessionTag.h"

// --- MinHook, declared locally --------------------------------------------
using MH_STATUS = int;
constexpr void* MH_ALL_HOOKS = nullptr;
extern "C" {
    MH_STATUS WINAPI MH_DisableHook(void* pTarget);
    MH_STATUS WINAPI MH_RemoveHook(void* pTarget);
    MH_STATUS WINAPI MH_Uninitialize(void);
}

// ---- build knobs ----------------------------------------------------------
#define ARCTIC_LOGGING     0    // 1 = debug, 0 = silent release
#define ARCTIC_SCRUB_PE    0    // Preserve headers required by Windows resource lookup.

extern std::atomic<bool> gArcticStopRequested;
bool RunArcticInternal(HMODULE instance);

namespace {

    HANDLE gThread = nullptr;
    bool   gHooksRemoved = false;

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

#if ARCTIC_SCRUB_PE
    void ScrubHeaders(HMODULE mod) {
        if (!mod) return;
        auto* base = reinterpret_cast<unsigned char*>(mod);
        auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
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
#endif

    // ---- overlay --------------------------------------------------------------

    DWORD WINAPI OverlayThread(LPVOID module) {
        Log("overlay start pid=%lu\r\n", GetCurrentProcessId());
#if ARCTIC_SCRUB_PE
        ScrubHeaders(static_cast<HMODULE>(module));
#endif
        volatile DWORD code = 0;
        volatile bool retainModule = true;
        __try {
            retainModule = RunArcticInternal(static_cast<HMODULE>(module));
            Log("overlay returned\r\n");
        }
        __except (code = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {
            Log("overlay crashed code=0x%08lX\r\n", code);
        }
        if (!retainModule) {
            // RunArcticInternal has already uninitialized MinHook, or exited
            // before installing hooks. Do not repeat hook teardown in DllMain.
            gHooksRemoved = true;
            // The drain excludes this worker. Release the loader reference and
            // terminate atomically, never returning into the unmapped image.
            FreeLibraryAndExitThread(static_cast<HMODULE>(module), 0);
        }
        // Failed initialization/SEH must not leave active callbacks unloadable.
        HMODULE pinned = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
            reinterpret_cast<LPCWSTR>(&OverlayThread), &pinned);
        for (;;) Sleep(1000);
    }

} // namespace

// Called by the runtime teardown on the overlay thread, immediately before
// FreeLibraryAndExitThread. Idempotent; DETACH also calls it as a backstop.
void ArcticRemoveHooks() {
    if (gHooksRemoved) return;
    gHooksRemoved = true;

    const MH_STATUS disabled = MH_DisableHook(MH_ALL_HOOKS);
    Log("MH_DisableHook -> %d\r\n", disabled);

    // The game thread may still be executing inside a detour right now. Give it
    // time to return before the trampolines are freed underneath it.
    Sleep(50);

    const MH_STATUS removed = MH_RemoveHook(MH_ALL_HOOKS);
    Log("MH_RemoveHook -> %d\r\n", removed);
    MH_Uninitialize();
    Log("hooks removed\r\n");
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);       // no further callbacks
        if (!IsHostProcess()) return FALSE;      // unload on foreign hosts
        gArcticStopRequested.store(false, std::memory_order_relaxed);
        gHooksRemoved = false;

        gThread = CreateThread(nullptr, 0, OverlayThread, module, 0, nullptr);
        return gThread != nullptr;
    }

    if (reason == DLL_PROCESS_DETACH) {
        gArcticStopRequested.store(true, std::memory_order_release);

        // Wait for the overlay thread to leave the DLL before it unmaps.
        if (gThread && GetThreadId(gThread) != GetCurrentThreadId()) {
            if (WaitForSingleObject(gThread, 0) == WAIT_OBJECT_0) {
                Log("detach: thread already exited\r\n");
            }
            else {
                // Process exit (reserved != nullptr) runs under loader lock, so
                // keep that wait short; a real unload gets the full window.
                const DWORD waited = WaitForSingleObject(gThread, reserved ? 250u : 5000u);
                if (waited == WAIT_OBJECT_0) Log("detach: thread exited\r\n");
                else Log("detach: TIMEOUT, unmapping under a live thread\r\n");
            }
        }
        else if (gThread) {
            Log("detach: on the overlay thread\r\n");
        }

        // Backstop: the teardown may have faulted before reaching the unhook.
        ArcticRemoveHooks();

        if (gThread) { CloseHandle(gThread); gThread = nullptr; }
        return TRUE;
    }
    return TRUE;
}
