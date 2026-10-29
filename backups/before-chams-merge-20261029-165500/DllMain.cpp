#include <windows.h>
#include <atomic>
#include <cwchar>

extern std::atomic<bool> gArcticStopRequested;
bool RunArcticInternal(HMODULE instance);

namespace {
DWORD WINAPI OverlayThread(void* module) {
    if (!RunArcticInternal(static_cast<HMODULE>(module)))
        FreeLibraryAndExitThread(static_cast<HMODULE>(module), 0);
    // Installed callbacks may still be returning or chained by other overlays.
    // Keep the DLL resident after stop rather than risk returning into freed code.
    return 0;
}
}

extern "C" __declspec(dllexport) void ArcticRequestStop() {
    gArcticStopRequested.store(true);
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        // DllMain also runs on OS-created threads with small stacks. Do not
        // reserve a large automatic buffer in its prologue for every reason.
        auto path = static_cast<wchar_t*>(HeapAlloc(GetProcessHeap(), 0, 32768 * sizeof(wchar_t)));
        if (!path) return FALSE;
        const DWORD len = GetModuleFileNameW(nullptr, path, 32768);
        const wchar_t* name = len && len < 32768 ? std::wcsrchr(path, L'\\') : nullptr;
        const bool supported = name && _wcsicmp(name + 1, L"cs2.exe") == 0;
        HeapFree(GetProcessHeap(), 0, path);
        if (!supported) return FALSE;
        DisableThreadLibraryCalls(module);
        HANDLE thread = CreateThread(nullptr, 0, OverlayThread, module, 0, nullptr);
        if (!thread) return FALSE;
        CloseHandle(thread);
    }
    return TRUE;
}
