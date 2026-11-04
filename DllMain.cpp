#include <windows.h>
#include <atomic>
#include <cwchar>
#include <iterator>
#include <string.h>          // _wcsicmp

extern std::atomic<bool> gArcticStopRequested;
bool RunArcticInternal(HMODULE instance);

// DLL_PROCESS_ATTACH: gate on host exe, then run overlay logic on a worker
// thread. DLL_PROCESS_DETACH: signal stop, join, close. The worker never calls
// FreeLibraryAndExitThread, so the join must succeed before we return.
namespace {
std::atomic<bool> gStop{false};
HANDLE gThread = nullptr;

DWORD WINAPI OverlayThread(LPVOID module) {
    RunArcticInternal(static_cast<HMODULE>(module));
    return 0;
}

bool IsHostProcess(const wchar_t* expected) {
    wchar_t path[32768];
    constexpr DWORD pathCapacity = static_cast<DWORD>(std::size(path));
    SetLastError(0);
    const DWORD len = GetModuleFileNameW(nullptr, path, pathCapacity);
    if (!len) return false;
    if (len >= pathCapacity ||
        (len == MAX_PATH && GetLastError() == ERROR_INSUFFICIENT_BUFFER))
        return false;
    const wchar_t* name = std::wcsrchr(path, L'\\');
    return name && _wcsicmp(name + 1, expected) == 0;
}
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID reserved) {
    switch (reason) {
    case DLL_PROCESS_ATTACH:
        if (!IsHostProcess(L"cs2.exe")) return FALSE;
        DisableThreadLibraryCalls(module);
        gStop.store(false, std::memory_order_relaxed);
        gThread = CreateThread(nullptr, 0, OverlayThread, module, 0, nullptr);
        return gThread != nullptr;

    case DLL_PROCESS_DETACH: {
        gStop.store(true, std::memory_order_release);
        gArcticStopRequested.store(true, std::memory_order_release);
        if (!gThread) break;
        if (GetThreadId(gThread) != GetCurrentThreadId()) {
            // Process exit (reserved != null) happens under the loader lock with
            // no recovery path; a normal FreeLibrary gets the longer grace period.
            const DWORD timeout = reserved ? 1500u : 10000u;
            WaitForSingleObject(gThread, timeout);   // see note below on failure
        }
        CloseHandle(gThread);
        gThread = nullptr;
        break;
    }
    }
    return TRUE;
}