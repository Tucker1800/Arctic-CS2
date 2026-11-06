#include <windows.h>
#include <atomic>
std::atomic<bool> gArcticStopRequested{false};
std::atomic<HANDLE> stopEvent{nullptr};
// Exercise the production DllMain/OverlayThread with a bounded, hook-free runtime.
bool RunArcticInternal(HMODULE) {
    while (!stopEvent.load()) Sleep(1);
    WaitForSingleObject(stopEvent.load(), INFINITE);
    return false;
}
extern "C" __declspec(dllexport) void ArmStop(HANDLE event) {stopEvent = event;}
extern "C" int WINAPI MH_DisableHook(void*) {return 0;}
extern "C" int WINAPI MH_RemoveHook(void*) {return 0;}
extern "C" int WINAPI MH_Uninitialize() {return 0;}
