#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// Diagnostic DLL: no worker, graphics device, hooks, input handling, scans,
// networking, or game-memory changes. Load only in a fresh test session.
extern "C" void Dx11Refl() {}

BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,LPVOID) {
    if(reason==DLL_PROCESS_ATTACH)DisableThreadLibraryCalls(module);
    return TRUE;
}
