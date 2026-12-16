extern "C" void ArcticRegisterHook(void* target, void* trampoline); // shim registry
extern "C" void ArcticRegisterHook(void* target, void* trampoline); // shim registry
#include "src/runtime/ModuleNames.h"
#include "src/runtime/SdlMenuInput.hpp"
#include "src/runtime/DiagnosticMode.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <atomic>

namespace {
using SetRelative=bool(__cdecl*)(void*,bool);
using GetRelative=bool(__cdecl*)(void*);
using GetSdlFocus=void*(__cdecl*)();
using ReadRelative=unsigned int(__cdecl*)(float*,float*);
using WarpMouse=void(__cdecl*)(void*,float,float);
SetRelative original=nullptr;
ReadRelative originalRead=nullptr;
WarpMouse originalWarp=nullptr;
GetRelative getRelative=nullptr;
GetSdlFocus getFocus=nullptr;
void* target=nullptr;
void* readTarget=nullptr;
void* warpTarget=nullptr;
UINT applyMessage=0;
std::atomic<bool> requested{false},owned{false},pending{false};
std::atomic<unsigned> state{0};
// Only the window/SDL main thread accesses these values.
void* controlledWindow=nullptr;
bool gameWantsRelative=false;
bool changingMode=false;
bool ApplyRelative(void* window,bool enabled) {
    const bool previous=changingMode;
    changingMode=true;
    const bool result=original(window,enabled);
    changingMode=previous;
    return result;
}
bool BlocksMotion() {
    return !runtime_diagnostics::Bypassed() && (requested.load() || owned.load());
}
void DrainMotion() {
    float x=0.f,y=0.f;
    originalRead(&x,&y);
}
unsigned int __cdecl InterceptRead(float* x,float* y) {
    // Consume SDL's accumulator even when the game receives neutral input.
    // Otherwise movement made over the menu is replayed when it closes.
    const auto buttons=originalRead(x,y);
    if(!BlocksMotion())return buttons;
    if(x)*x=0.f;
    if(y)*y=0.f;
    return 0;
}
void __cdecl InterceptWarp(void* window,float x,float y) {
    // A warp in absolute mode produces motion events. Ignore game recentering
    // while the overlay controls this window; leave other SDL windows alone.
    if(!changingMode && BlocksMotion() && controlledWindow && (!window || window==controlledWindow))return;
    originalWarp(window,x,y);
}
bool __cdecl Intercept(void* window,bool enabled) {
    if(runtime_diagnostics::Bypassed())return original(window,enabled);
    if(owned.load() && window==controlledWindow) {
        gameWantsRelative=enabled;
        if(!getRelative(window))return true;
        return ApplyRelative(window,false);
    }
    return original(window,enabled);
}
}
namespace menu_input {
bool Install() {
    if(state.load())return true;
    HMODULE sdl=GetModuleHandleW(arctic::names::Sdl3());
    if(!sdl) return false;
    target=reinterpret_cast<void*>(GetProcAddress(sdl,"SDL_SetWindowRelativeMouseMode"));
    getRelative=reinterpret_cast<GetRelative>(GetProcAddress(sdl,"SDL_GetWindowRelativeMouseMode"));
    getFocus=reinterpret_cast<GetSdlFocus>(GetProcAddress(sdl,"SDL_GetKeyboardFocus"));
    readTarget=reinterpret_cast<void*>(GetProcAddress(sdl,"SDL_GetRelativeMouseState"));
    warpTarget=reinterpret_cast<void*>(GetProcAddress(sdl,"SDL_WarpMouseInWindow"));
    applyMessage=RegisterWindowMessageW(L"Arctic.Internal.ApplyMenuMouse.v1");
    if(!target || !getRelative || !getFocus || !readTarget || !warpTarget || !applyMessage) return false;
    void* targets[]={target,readTarget,warpTarget};
    void* callbacks[]={reinterpret_cast<void*>(Intercept),reinterpret_cast<void*>(InterceptRead),reinterpret_cast<void*>(InterceptWarp)};
    void** originals[]={reinterpret_cast<void**>(&original),reinterpret_cast<void**>(&originalRead),reinterpret_cast<void**>(&originalWarp)};
    unsigned created=0;
    for(;created<3;++created) {
        if(MH_CreateHook(targets[created],callbacks[created],originals[created])!=MH_OK)break;
    }
    for(unsigned i=0;i<created;++i) ArcticRegisterHook(targets[i], *originals[i]);
    for(unsigned i=0;i<created;++i) ArcticRegisterHook(targets[i], *originals[i]);
    unsigned enabled=0;
    if(created==3)for(;enabled<3;++enabled)if(MH_EnableHook(targets[enabled])!=MH_OK)break;
    if(created!=3 || enabled!=3) {
        for(unsigned i=0;i<enabled;++i)MH_DisableHook(targets[i]);
        for(unsigned i=0;i<created;++i)MH_RemoveHook(targets[i]);
        original=nullptr;originalRead=nullptr;originalWarp=nullptr;
        return false;
    }
    state=1;return true;
}
void Request(HWND window,bool open) {
    requested=open;
    if(!state.load()) return;
    if(open==owned.load() && !pending.load()) return;
    if(!pending.exchange(true) && !PostMessageW(window,applyMessage,0,0)) pending=false;
}
bool HandleMessage(UINT message) {
    if(!state.load() || !applyMessage || message!=applyMessage) return false;
    const bool open=requested.load();
    if(open && !owned.load()) {
        controlledWindow=getFocus();
        if(controlledWindow) {
            gameWantsRelative=getRelative(controlledWindow);
            if(ApplyRelative(controlledWindow,false)) {DrainMotion();owned=true;state=2;}
            else {controlledWindow=nullptr;state=3;}
        }
    } else if(!open && owned.load()) {
        // Call the trampoline so restoration bypasses our override.
        DrainMotion();
        if(ApplyRelative(controlledWindow,gameWantsRelative)) {
            DrainMotion();
            owned=false;controlledWindow=nullptr;state=1;
        } else state=3;
    }
    pending=false;
    return true;
}
bool Released(){return !owned.load() && !pending.load();}
bool Disable(){
    if(!original)return true;
    // A pending SDL message must not block unhook: the drain covers any call
    // still in flight and the registry pass sweeps the slots regardless.
    bool ok=true;
    void* targets[]={target,readTarget,warpTarget};
    for(auto address:targets) {
        const auto result=MH_DisableHook(address);
        ok=(result==MH_OK || result==MH_ERROR_DISABLED) && ok;
    }
    return ok;
}
const char* Status(){switch(state.load()) {
    case 1:return "Mouse: SDL3 adapter ready";
    case 2:return "Mouse: released for menu";
    case 3:return "Mouse: SDL3 mode change failed";
    default:return "Mouse: SDL3 adapter unavailable";
}}
}

