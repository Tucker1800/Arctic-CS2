#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <atomic>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <iterator>
#include "src/runtime/SessionTag.h"
#include "src/runtime/XorStr.hpp"

// --- MinHook, declared locally --------------------------------------------
using MH_STATUS = int;
constexpr void* MH_ALL_HOOKS = nullptr;
extern "C" {
    MH_STATUS WINAPI MH_DisableHook(void* pTarget);
    MH_STATUS WINAPI MH_RemoveHook(void* pTarget);
    MH_STATUS WINAPI MH_Uninitialize(void);
}

// ---- build knobs ----------------------------------------------------------
#define ARCTIC_LOGGING     1    // 1 = debug, 0 = silent release
#define ARCTIC_SCRUB_PE    1    // Zero PE headers once the loader is done with them.

extern std::atomic<bool> gArcticStopRequested;
bool RunArcticInternal(HMODULE instance);

namespace {

    HANDLE gThread = nullptr;
    bool   gHooksRemoved = false;

    // Loader structures. winternl.h omits InInitializationOrderLinks, so the
    // layout is declared here rather than pulled from the SDK.
    struct UniStr {
        USHORT Length;
        USHORT MaximumLength;
        PWSTR  Buffer;
    };
    struct LdrEntry {
        LIST_ENTRY InLoadOrderLinks;
        LIST_ENTRY InMemoryOrderLinks;
        LIST_ENTRY InInitializationOrderLinks;
        void* DllBase;
        void* EntryPoint;
        ULONG SizeOfImage;
        UniStr FullDllName;
        UniStr BaseDllName;
    };
    struct PebLdr {
        ULONG Length;
        BOOLEAN Initialized;
        PVOID SsHandle;
        LIST_ENTRY InLoadOrderModuleList;
        LIST_ENTRY InMemoryOrderModuleList;
        LIST_ENTRY InInitializationOrderModuleList;
    };

    // ---- helpers --------------------------------------------------------------

    // Narrow where the call takes char*, wide only where SessionName and the
    // path comparison genuinely need wchar_t.
    constexpr XorArr<sizeof("client.dll"), 'q'> kClientDll{ "client.dll" };
    constexpr XorArr<sizeof("tier0.dll"), 'r'> kTier0Dll{ "tier0.dll" };
    constexpr XorWArr<sizeof(L"cs2.exe") / sizeof(wchar_t), L's'> kCs2Exe{ L"cs2.exe" };
    constexpr XorWArr<sizeof(L"cl") / sizeof(wchar_t), L't'> kLogPrefix{ L"cl" };
    constexpr XorWArr<sizeof(L".tmp") / sizeof(wchar_t), L'u'> kLogSuffix{ L".tmp" };
    constexpr std::size_t kLogNameReserve = 15;   // sizeof(L"cl00000000.tmp")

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
        char client[sizeof(kClientDll.d)], tier0[sizeof(kTier0Dll.d)];
        Dec(kClientDll, client);
        Dec(kTier0Dll, tier0);
        if (GetModuleHandleA(client) && GetModuleHandleA(tier0))
            return true;

        wchar_t path[1024];
        const DWORD len = GetModuleFileNameW(nullptr, path, DWORD(std::size(path)));
        if (!len || len >= DWORD(std::size(path))) return false;
        const wchar_t* name = LastPathComponent(path);
        if (!name) return false;
        wchar_t exe[sizeof(kCs2Exe.d) / sizeof(wchar_t)];
        Dec(kCs2Exe, exe);
        return EqualsNoCase(name + 1, exe);
    }

#if ARCTIC_LOGGING
    HANDLE  gLogFile = INVALID_HANDLE_VALUE;
    wchar_t gLogPath[MAX_PATH];
    bool    gLogResolved = false;

    // Opened once and held. The per-call CreateFile/CloseHandle pair cost three
    // syscalls per line, which matters once call sites sit on hot paths.
    HANDLE LogFile() {
        if (gLogFile != INVALID_HANDLE_VALUE) return gLogFile;
        if (!gLogResolved) {
            wchar_t dir[MAX_PATH];
            const DWORD dlen = GetTempPathW(MAX_PATH, dir);
            if (!dlen || dlen > std::size(gLogPath) - kLogNameReserve) return INVALID_HANDLE_VALUE;
            std::wmemcpy(gLogPath, dir, dlen);
            wchar_t prefix[sizeof(kLogPrefix.d) / sizeof(wchar_t)];
            wchar_t suffix[sizeof(kLogSuffix.d) / sizeof(wchar_t)];
            Dec(kLogPrefix, prefix);
            Dec(kLogSuffix, suffix);
            SessionName(gLogPath + dlen, std::size(gLogPath) - dlen, prefix, suffix);
            gLogResolved = true;
        }
        gLogFile = CreateFileW(gLogPath, FILE_APPEND_DATA,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        return gLogFile;
    }

    void Log(const char* fmt, ...) {
        const HANDLE f = LogFile();
        if (f == INVALID_HANDLE_VALUE) return;
        char buf[512];
        va_list a; va_start(a, fmt);
        const int n = _vsnprintf_s(buf, sizeof buf, _TRUNCATE, fmt, a);
        va_end(a);
        if (n <= 0) return;
        DWORD w;
        WriteFile(f, buf, DWORD(n), &w, nullptr);   // append-data handles EOF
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

        auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE) return;

        const SIZE_T imageSize = nt->OptionalHeader.SizeOfImage;
        if (!imageSize) return;

        const SIZE_T secTable = lfanew + 4 + sizeof(IMAGE_FILE_HEADER) + nt->FileHeader.SizeOfOptionalHeader;
        const SIZE_T secCount = nt->FileHeader.NumberOfSections;
        const SIZE_T secSpan = (secCount <= 96) ? secCount * sizeof(IMAGE_SECTION_HEADER) : 0;
        SIZE_T span = secSpan ? secTable + secSpan : lfanew + sizeof(IMAGE_NT_HEADERS);
        if (span > imageSize) span = imageSize;

        // Header span only. Restoring `old` over the whole image would strip
        // PAGE_EXECUTE_READ from .text and fault on the first call into it.
        DWORD old = 0;
        if (!VirtualProtect(base, span, PAGE_READWRITE, &old)) return;

        // RtlImageNtHeader validates e_magic and the PE signature, and resource
        // lookup runs through it. Both must survive or FindResource fails.
        const WORD keepMagic = *reinterpret_cast<WORD*>(base);
        const WORD keepLfanew = *reinterpret_cast<WORD*>(base + 0x3C);
        SecureZeroMemory(base, 0x3C);
        *reinterpret_cast<WORD*>(base) = keepMagic;
        *reinterpret_cast<WORD*>(base + 0x3C) = keepLfanew;

        for (SIZE_T i = 0x40; i + 8 <= lfanew; ++i) {
            if (*reinterpret_cast<const DWORD*>(base + i) == 0x68636952) { // 'Rich'
                SecureZeroMemory(base + 0x40, (i + 8) - 0x40);
                break;
            }
        }

        nt->FileHeader.TimeDateStamp = 0;

        for (SIZE_T i = 0; i < secCount && i < 96; ++i)
            SecureZeroMemory(base + secTable + i * sizeof(IMAGE_SECTION_HEADER), IMAGE_SIZEOF_SHORT_NAME);

        DWORD ignored = 0;
        VirtualProtect(base, span, old, &ignored);

        // Debug data lives in a later, read-only section. Protect each entry on
        // its own and restore it on its own.
        const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
        if (!dir.Size || dir.VirtualAddress >= imageSize) return;
        auto* dbg = reinterpret_cast<IMAGE_DEBUG_DIRECTORY*>(base + dir.VirtualAddress);
        const SIZE_T count = dir.Size / sizeof(IMAGE_DEBUG_DIRECTORY);
        for (SIZE_T i = 0; i < count && i < 16; ++i) {
            if (dbg[i].Type != IMAGE_DEBUG_TYPE_CODEVIEW || dbg[i].SizeOfData <= 24) continue;
            if (SIZE_T(dbg[i].AddressOfRawData) + dbg[i].SizeOfData > imageSize) continue;
            auto* path = base + dbg[i].AddressOfRawData;
            DWORD dbgOld = 0;
            if (!VirtualProtect(path, dbg[i].SizeOfData, PAGE_READWRITE, &dbgOld)) continue;
            SecureZeroMemory(path + 24, dbg[i].SizeOfData - 24);
            DWORD dbgIgnored = 0;
            VirtualProtect(path, dbg[i].SizeOfData, dbgOld, &dbgIgnored);
        }
    }

    // Detach from all three PEB loader lists. Must run after imports, TLS and
    // every LoadLibrary call are complete, and after the PIN — the pin resolves
    // by base address through these same lists. DllBase and SizeOfImage stay
    // intact so RtlPcToFileHeader can still find our .pdata when unwinding.
    bool UnlinkSelf(HMODULE self) {
        const auto peb = *reinterpret_cast<PebLdr**>(__readgsqword(0x60) + 0x18);
        if (!peb) return false;
        const auto head = &peb->InLoadOrderModuleList;
        for (auto e = head->Flink; e != head; e = e->Flink) {
            auto* mod = reinterpret_cast<LdrEntry*>(
                reinterpret_cast<unsigned char*>(e) - offsetof(LdrEntry, InLoadOrderLinks));
            if (mod->DllBase != self) continue;

            mod->InLoadOrderLinks.Blink->Flink = mod->InLoadOrderLinks.Flink;
            mod->InLoadOrderLinks.Flink->Blink = mod->InLoadOrderLinks.Blink;
            mod->InMemoryOrderLinks.Blink->Flink = mod->InMemoryOrderLinks.Flink;
            mod->InMemoryOrderLinks.Flink->Blink = mod->InMemoryOrderLinks.Blink;
            mod->InInitializationOrderLinks.Blink->Flink = mod->InInitializationOrderLinks.Flink;
            mod->InInitializationOrderLinks.Flink->Blink = mod->InInitializationOrderLinks.Blink;
            return true;
        }
        return false;
    }
#endif

    // ---- overlay --------------------------------------------------------------

    DWORD WINAPI OverlayThread(LPVOID module) {
        Log("overlay start pid=%lu\r\n", GetCurrentProcessId());
        volatile DWORD code = 0;
        volatile bool retainModule = true;
#if ARCTIC_SCRUB_PE
        __try { ScrubHeaders(static_cast<HMODULE>(module)); }
        __except (code = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {
            Log("scrub fault 0x%08lX\r\n", code);
        }
#endif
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
            HMODULE loaded = nullptr;
            if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                    reinterpret_cast<LPCWSTR>(&OverlayThread), &loaded) &&
                loaded == static_cast<HMODULE>(module)) {
                // Transfer control out of the DLL before releasing its last reference.
                Log("releasing Windows-loaded module\r\n");
                FreeLibraryAndExitThread(loaded, 0);
            }
            // For a manually mapped image, leave release to the mapper.
            Log("worker stopped; manual mapping retained\r\n");
            return 0;
        }
        // Failed initialization/SEH must not leave active callbacks unloadable.
        // Pin resolves by address through the load list, so it must precede the
        // unlink. If the pin fails the entry stays linked, which is the safer
        // state: RtlPcToFileHeader keeps working for unwind and lookups.
        HMODULE pinned = nullptr;
        const bool pinOk = GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
            reinterpret_cast<LPCWSTR>(&OverlayThread), &pinned) != FALSE;
        Log("pin %s\r\n", pinOk ? "ok" : "FAILED");
#if ARCTIC_SCRUB_PE
        if (pinOk) {
            __try {
                if (!UnlinkSelf(static_cast<HMODULE>(module)))
                    Log("unlink: entry not found\r\n");
            }
            __except (code = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {
                Log("unlink fault 0x%08lX\r\n", code);
            }
        }
#endif
        for (;;) Sleep(1000);
    }

} // namespace

// Called by the runtime teardown on the overlay thread, immediately before the
// thread exits. Idempotent; DETACH also calls it as a backstop.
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

#if ARCTIC_LOGGING
    if (gLogFile != INVALID_HANDLE_VALUE) {
        CloseHandle(gLogFile);
        gLogFile = INVALID_HANDLE_VALUE;
        if (gLogResolved) DeleteFileW(gLogPath);
    }
#endif
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        // Manual-mapped images are not resolvable by handle, so this commonly
        // fails there. It only suppresses per-thread callbacks, and once the
        // entry is unlinked the loader stops walking us anyway: not fatal.
        const BOOL callsOff = DisableThreadLibraryCalls(module);
        Log("attach: DisableThreadLibraryCalls=%d\r\n", callsOff);
        if (!IsHostProcess()) {
            Log("attach: foreign host, unloading\r\n");
            return FALSE;                        // unload on foreign hosts
        }
        gArcticStopRequested.store(false, std::memory_order_relaxed);
        gHooksRemoved = false;

        gThread = CreateThread(nullptr, 0, OverlayThread, module, 0, nullptr);
        Log("attach: thread=%p\r\n", gThread);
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
                // keep that wait short; a real unload gets the fuller window.
                const DWORD waited = WaitForSingleObject(gThread, reserved ? 250u : 750u);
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