#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <atomic>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <cwchar>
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

extern std::atomic<bool> gArcticStopRequested;
bool RunArcticInternal(HMODULE instance);

namespace {

    HANDLE gThread = nullptr;
    bool   gHooksRemoved = false;

    // How long the overlay thread waits before touching the CRT, and how long it
    // then waits between stop-flag polls.
    constexpr DWORD kOverlayStartDelayMs = 300;
    constexpr DWORD kOverlayPollMs = 25;
    constexpr int   kOverlayPollCount = 2000;   // 50 s, inside the mapper's budget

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

    // Returns the leaf itself rather than the separator, so no caller has to add
    // one and get it wrong on a path with no separator.
    const wchar_t* LeafOf(const wchar_t* path) {
        const wchar_t* leaf = path;
        for (const wchar_t* p = path; *p; ++p)
            if (*p == L'\\' || *p == L'/') leaf = p + 1;
        return leaf;
    }

    // A loader-mapped module lives in a MEM_IMAGE region; a manual map allocates
    // private memory. That is the only discriminator available from inside the DLL
    // and it needs no loader cooperation. It decides who owns the last reference.
    bool IsLoaderMapped(HMODULE module) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(module, &mbi, sizeof mbi) != sizeof mbi) return true;
        return mbi.Type == MEM_IMAGE;
    }

#if ARCTIC_LOGGING
    HANDLE  gLogFile = INVALID_HANDLE_VALUE;
    wchar_t gLogPath[MAX_PATH];
    bool    gLogResolved = false;
    // Set once the file has been closed and deleted. Without it the next Log after
    // teardown reopens and recreates the file, leaving a stray per unload.
    bool    gLogClosed = false;
    SRWLOCK gLogLock = SRWLOCK_INIT;

    // Opened once and held. The per-call CreateFile/CloseHandle pair cost three
    // syscalls per line, which matters once call sites sit on hot paths.
    HANDLE LogFile() {
        if (gLogClosed) return INVALID_HANDLE_VALUE;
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

    // Called with the lock held.
    void CloseLogLocked() {
        if (gLogClosed) return;
        gLogClosed = true;
        if (gLogFile != INVALID_HANDLE_VALUE) {
            CloseHandle(gLogFile);
            gLogFile = INVALID_HANDLE_VALUE;
        }
        if (gLogResolved) DeleteFileW(gLogPath);
    }

    void CloseLog() {
        AcquireSRWLockExclusive(&gLogLock);
        CloseLogLocked();
        ReleaseSRWLockExclusive(&gLogLock);
    }

    // Exclusive while writing: DllMain and the overlay thread both log, and append
    // data does not keep two lines from interleaving.
    void Log(const char* fmt, ...) {
        char buf[512];
        va_list a;
        va_start(a, fmt);
        const int n = _vsnprintf_s(buf, sizeof buf, _TRUNCATE, fmt, a);
        va_end(a);
        // _TRUNCATE returns -1 on truncation but the buffer still holds the text.
        const std::size_t length = n > 0 ? std::size_t(n) : strnlen_s(buf, sizeof buf);
        if (!length) return;

        AcquireSRWLockExclusive(&gLogLock);
        const HANDLE f = LogFile();
        if (f != INVALID_HANDLE_VALUE) {
            DWORD w = 0;
            WriteFile(f, buf, DWORD(length), &w, nullptr);   // append-data handles EOF
        }
        ReleaseSRWLockExclusive(&gLogLock);
    }
#else
#define Log(...) ((void)0)
    void CloseLog() {}
#endif


    // True only for the CS2 host. Module presence survives a renamed exe.
    // Every step is logged: the whole call chain is shim-dependent under a manual
    // map, so a null here and the step it came from have to be distinguishable.
    bool IsHostProcess() {
        char client[sizeof(kClientDll.d)], tier0[sizeof(kTier0Dll.d)];
        Dec(kClientDll, client);
        Dec(kTier0Dll, tier0);

        const HMODULE clientModule = GetModuleHandleA(client);
        const HMODULE tier0Module = GetModuleHandleA(tier0);
        Log("host: client.dll=%p tier0.dll=%p\r\n", clientModule, tier0Module);
        if (clientModule && tier0Module)
            return true;

        wchar_t path[1024];
        const DWORD len = GetModuleFileNameW(nullptr, path, DWORD(std::size(path)));
        Log("host: exe path len=%lu\r\n", len);
        if (!len || len >= DWORD(std::size(path))) return false;
        path[std::size(path) - 1] = 0;

        const wchar_t* leaf = LeafOf(path);
        wchar_t exe[sizeof(kCs2Exe.d) / sizeof(wchar_t)];
        Dec(kCs2Exe, exe);
        const bool match = EqualsNoCase(leaf, exe);
        Log("host: exe match=%d\r\n", match);
        return match;
    }


    // ---- overlay --------------------------------------------------------------

    DWORD WINAPI OverlayThread(LPVOID module) {
        // DllMain keeps using the CRT after CreateThread returns (every Log does),
        // and the CRT's per-thread-data publish is an unbounded lock cmpxchg spin:
        // whichever thread claims the slot first holds it until it reaches the
        // matching footer. Entering the CRT here at the same time deadlocks both
        // threads against each other with no timeout. Let the entry call unwind.
        Sleep(kOverlayStartDelayMs);

        Log("overlay start pid=%lu\r\n", GetCurrentProcessId());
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
            // Only a loader-owned image can be released this way. FreeLibrary on a
            // manual map would unmap the image behind the mapper's back, leaving it
            // holding a record for a base the loader already freed.
            if (IsLoaderMapped(static_cast<HMODULE>(module))) {
                HMODULE loaded = nullptr;
                if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                    reinterpret_cast<LPCWSTR>(&OverlayThread), &loaded) &&
                    loaded == static_cast<HMODULE>(module)) {
                    // Transfer control out of the DLL before releasing its last reference.
                    Log("releasing Windows-loaded module\r\n");
                    FreeLibraryAndExitThread(loaded, 0);
                }
            }
            // For a manually mapped image, leave release to the mapper.
            Log("worker stopped; manual mapping retained\r\n");
            return 0;
        }
        // Failed initialization/SEH must not leave active callbacks unloadable.
        HMODULE pinned = nullptr;
        const bool pinOk = GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
            reinterpret_cast<LPCWSTR>(&OverlayThread), &pinned) != FALSE;
        Log("pin %s\r\n", pinOk ? "ok" : "FAILED");
        // Short sleeps and the stop flag is polled: detach waits on this thread and a
        // one-second sleep parks it in ntdll, where nothing can see it is still in the
        // image. 25 ms keeps detach under a frame and lets the thread exit on its own
        // instead of being unmapped from under. The loop is bounded so a stalled
        // runtime reports a stop instead of holding the mapper for its whole budget.
        for (int i = 0; i < kOverlayPollCount; ++i) {
            if (gArcticStopRequested.load(std::memory_order_acquire)) break;
            Sleep(kOverlayPollMs);
        }
        Log("overlay loop exited\r\n");
        return 0;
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

    // Teardown lives here, not in DETACH: on a manual map the runtime calls this
    // before the thread exits and DETACH may follow much later or not at all.
    // gLogClosed keeps a later Log from recreating the file.
    CloseLog();
}


BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        // Log first: it is the one call whose failure shows up as a missing file
        // rather than as a silent crash.
        Log("attach: entry module=%p\r\n", module);

        // Our shim answers TRUE without touching the entry, so thread callbacks keep
        // firing. Under a manual map that is what keeps per-thread TLS set up.
        const BOOL callsOff = DisableThreadLibraryCalls(module);
        Log("attach: DisableThreadLibraryCalls=%d\r\n", callsOff);

        const bool host = IsHostProcess();
        Log("attach: IsHostProcess=%d loader=%d\r\n", host, IsLoaderMapped(module));
        if (!host) {
            Log("attach: foreign host, unloading\r\n");
            CloseLog();
            return FALSE;                        // unload on foreign hosts
        }

        gArcticStopRequested.store(false, std::memory_order_relaxed);
        gHooksRemoved = false;

        gThread = CreateThread(nullptr, 0, OverlayThread, module, 0, nullptr);
        Log("attach: thread=%p\r\n", gThread);
        if (!gThread) {
            CloseLog();
            return FALSE;
        }
        return TRUE;
    }

    if (reason == DLL_PROCESS_DETACH) {
        if (reserved) return TRUE; // Windows is terminating the process.
        gArcticStopRequested.store(true, std::memory_order_release);

        // Wait for the overlay thread to leave the DLL before it unmaps. The thread
        // polls the stop flag every 25 ms, so this normally returns in one or two
        // frames.
        if (gThread && GetThreadId(gThread) != GetCurrentThreadId()) {
            if (WaitForSingleObject(gThread, 0) == WAIT_OBJECT_0) {
                Log("detach: thread already exited\r\n");
            }
            else {
                const DWORD waited = WaitForSingleObject(gThread, 5000u);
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
        CloseLog();
        return TRUE;
    }
    return TRUE;
}