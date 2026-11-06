#include "src/runtime/SdlMenuInput.hpp"
#include "src/runtime/DiagnosticMode.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <atomic>

namespace {
using SetRelative=bool(__cdecl*)(void*,bool);
using GetRelative=bool(__cdecl*)(void*);
using GetSdlFocus=void*(__cdecl*)();
SetRelative original=nullptr;
GetRelative getRelative=nullptr;
GetSdlFocus getFocus=nullptr;
void* target=nullptr;
UINT applyMessage=0;
std::atomic<bool> requested{false},owned{false},pending{false};
std::atomic<unsigned> state{0};
// Only the window/SDL main thread accesses these values.
void* controlledWindow=nullptr;
bool gameWantsRelative=false;
bool __cdecl Intercept(void* window,bool enabled) {
    if(runtime_diagnostics::Bypassed())return original(window,enabled);
    if(owned.load() && window==controlledWindow) {
        gameWantsRelative=enabled;
        return original(window,false);
    }
    return original(window,enabled);
}
}
namespace menu_input {
bool Install() {
    HMODULE sdl=GetModuleHandleW(L"SDL3.dll");
    if(!sdl) return false;
    target=reinterpret_cast<void*>(GetProcAddress(sdl,"SDL_SetWindowRelativeMouseMode"));
    getRelative=reinterpret_cast<GetRelative>(GetProcAddress(sdl,"SDL_GetWindowRelativeMouseMode"));
    getFocus=reinterpret_cast<GetSdlFocus>(GetProcAddress(sdl,"SDL_GetKeyboardFocus"));
    applyMessage=RegisterWindowMessageW(L"Arctic.Internal.ApplyMenuMouse.v1");
    if(!target || !getRelative || !getFocus || !applyMessage) return false;
    if(MH_CreateHook(target,reinterpret_cast<void*>(Intercept),reinterpret_cast<void**>(&original))!=MH_OK) return false;
    if(MH_EnableHook(target)!=MH_OK) return false;
    state=1;return true;
}
void Request(HWND window,bool open) {
    requested=open;
    if(!state.load()) return;
    if(open==owned.load() && !pending.load()) return;
    if(!pending.exchange(true) && !PostMessageW(window,applyMessage,0,0)) pending=false;
}
bool HandleMessage(UINT message) {
    if(!applyMessage || message!=applyMessage) return false;
    const bool open=requested.load();
    if(open && !owned.load()) {
        controlledWindow=getFocus();
        if(controlledWindow) {
            gameWantsRelative=getRelative(controlledWindow);
            if(original(controlledWindow,false)) {owned=true;state=2;}
            else {controlledWindow=nullptr;state=3;}
        }
    } else if(!open && owned.load()) {
        // Call the trampoline so restoration bypasses our override.
        if(original(controlledWindow,gameWantsRelative)) {
            owned=false;controlledWindow=nullptr;state=1;
        } else state=3;
    }
    pending=false;
    return true;
}
bool Released(){return !owned.load() && !pending.load();}
bool Disable(){return !target || !original || (Released() && MH_DisableHook(target)==MH_OK);}
const char* Status(){switch(state.load()) {
    case 1:return "Mouse: SDL3 adapter ready";
    case 2:return "Mouse: released for menu";
    case 3:return "Mouse: SDL3 mode change failed";
    default:return "Mouse: SDL3 adapter unavailable";
}}
}

