#include <windows.h>
#include <atomic>
#include <cstdarg>           // va_list
#include <cwchar>
#include <iterator>
#include <string.h>          // _wcsicmp

static void Log(const char* fmt, ...) {
    char buf[512];
    va_list a; va_start(a, fmt);
    const int n = wvsprintfA(buf, fmt, a);
    va_end(a);

    static const wchar_t* const paths[] = {
        L"C:\\Users\\Owner\\AppData\\Local\\Temp\\cheatlog.txt",
        L"C:\\Windows\\Temp\\cheatlog.txt",
        L"C:\\cheatlog.txt",
    };

    for (const wchar_t* p : paths) {
        HANDLE f = CreateFileW(p, FILE_APPEND_DATA, FILE_SHARE_READ,
            nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) continue;
        DWORD w; SetFilePointer(f, 0, nullptr, FILE_END);
        WriteFile(f, buf, (DWORD)n, &w, nullptr);
        CloseHandle(f);
        return;
    }
}

extern std::atomic<bool> gArcticStopRequested;
bool RunArcticInternal(HMODULE instance);

namespace {
    std::atomic<bool> gStop{ false };
    HANDLE gThread = nullptr;

    DWORD WINAPI OverlayThread(LPVOID module) {
        Log("overlay start pid=%lu\r\n", GetCurrentProcessId());

        HANDLE g = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE,
            GetCurrentProcessId());
        Log("self open=%p\r\n", g);
        if (g) CloseHandle(g);

        __try {
            RunArcticInternal(static_cast<HMODULE>(module));
            Log("overlay returned\r\n");
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {
            Log("overlay crashed code=0x%08lX\r\n", GetExceptionCode());
        }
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
        Log("dllmain attach\r\n");
        if (!IsHostProcess(L"cs2.exe")) {
            Log("wrong host pid=%lu\r\n", GetCurrentProcessId());
            return FALSE;
        }
        DisableThreadLibraryCalls(module);
        Log("attached pid=%lu\r\n", GetCurrentProcessId());
        gStop.store(false, std::memory_order_relaxed);
        gThread = CreateThread(nullptr, 0, OverlayThread, module, 0, nullptr);
        if (!gThread) Log("thread create failed\r\n");
        return gThread != nullptr;

    case DLL_PROCESS_DETACH: {
        gStop.store(true, std::memory_order_release);
        gArcticStopRequested.store(true, std::memory_order_release);
        if (!gThread) break;
        if (GetThreadId(gThread) != GetCurrentThreadId()) {
            const DWORD timeout = reserved ? 1500u : 10000u;
            WaitForSingleObject(gThread, timeout);
        }
        CloseHandle(gThread);
        gThread = nullptr;
        break;
    }
    }
    return TRUE;
}