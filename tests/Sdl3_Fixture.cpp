#include <windows.h>
static DWORD owner=0;
static bool relative=true;
static unsigned wrongThread=0;
extern "C" __declspec(dllexport) __declspec(noinline) bool SDL_SetWindowRelativeMouseMode(void*,bool enabled) {
    if(owner && owner!=GetCurrentThreadId()) ++wrongThread;
    relative=enabled;return true;
}
extern "C" __declspec(dllexport) bool SDL_GetWindowRelativeMouseMode(void*) {return relative;}
extern "C" __declspec(dllexport) void* SDL_GetKeyboardFocus(){return reinterpret_cast<void*>(1);}
extern "C" __declspec(dllexport) unsigned TestWrongThread(){return wrongThread;}
BOOL WINAPI DllMain(HINSTANCE,DWORD why,void*) {if(why==DLL_PROCESS_ATTACH) owner=GetCurrentThreadId();return TRUE;}
