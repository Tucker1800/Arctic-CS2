#include "src/runtime/SdlMenuInput.cpp"
#include <cassert>
#include <iostream>

extern "C" MH_STATUS WINAPI MH_CreateHook(LPVOID,LPVOID,LPVOID*) {return MH_OK;}
extern "C" MH_STATUS WINAPI MH_EnableHook(LPVOID) {return MH_OK;}
extern "C" MH_STATUS WINAPI MH_DisableHook(LPVOID) {return MH_OK;}
extern "C" MH_STATUS WINAPI MH_RemoveHook(LPVOID) {return MH_OK;}

namespace {
int fakeWindow=0,otherWindow=0,warps=0,modeCalls=0;
bool relative=true,failMode=false;
float accumulatedX=0.f,accumulatedY=0.f;
unsigned int ReadMotion(float* x,float* y) {
    if(x)*x=accumulatedX;
    if(y)*y=accumulatedY;
    accumulatedX=accumulatedY=0.f;
    return 1;
}
void Warp(void*,float,float) {++warps;accumulatedX=640.f;accumulatedY=360.f;}
bool SetMode(void* window,bool enabled) {
    ++modeCalls;
    if(failMode)return false;
    relative=enabled;
    InterceptWarp(window,640.f,360.f);
    return true;
}
bool GetMode(void*) {return relative;}
void* Focus() {return &fakeWindow;}
}

int main() {
    original=SetMode;originalRead=ReadMotion;originalWarp=Warp;
    getRelative=GetMode;getFocus=Focus;applyMessage=WM_APP+31;state=1;
    float x=0.f,y=0.f;
    accumulatedX=12.f;accumulatedY=-3.f;
    assert(InterceptRead(&x,&y)==1 && x==12.f && y==-3.f);

    // Opening must block camera input before the posted mode change executes.
    requested=true;pending=true;accumulatedX=100.f;
    assert(InterceptRead(&x,&y)==0 && x==0.f && y==0.f);
    assert(menu_input::HandleMessage(applyMessage));
    assert(owned && !pending && !relative && warps==1);
    assert(accumulatedX==0.f && accumulatedY==0.f);
    const auto calls=modeCalls;
    assert(Intercept(&fakeWindow,true));
    assert(modeCalls==calls && !relative); // Do not reset the mode every frame.
    InterceptWarp(&fakeWindow,10.f,20.f);
    InterceptWarp(nullptr,10.f,20.f);
    assert(warps==1);
    InterceptWarp(&otherWindow,10.f,20.f);
    assert(warps==2);
    assert(InterceptRead(nullptr,nullptr)==0 && accumulatedX==0.f);

    // Closing restores the game's latest mode and drains transition motion.
    requested=false;pending=true;accumulatedX=999.f;
    assert(InterceptRead(&x,&y)==0);
    assert(menu_input::HandleMessage(applyMessage));
    assert(!owned && relative && menu_input::Released());
    assert(InterceptRead(&x,&y)==1 && x==0.f && y==0.f);
    accumulatedX=4.f;
    assert(InterceptRead(&x,&y)==1 && x==4.f);

    // A failed restore keeps input isolated until a later successful retry.
    requested=true;menu_input::HandleMessage(applyMessage);
    requested=false;failMode=true;menu_input::HandleMessage(applyMessage);
    assert(owned && state==3 && !menu_input::Disable());
    accumulatedX=500.f;assert(InterceptRead(&x,&y)==0 && x==0.f);
    failMode=false;menu_input::HandleMessage(applyMessage);
    assert(menu_input::Released());

    // Preserve absolute mode when the game changes its own menu/focus state.
    requested=true;menu_input::HandleMessage(applyMessage);
    assert(Intercept(&fakeWindow,false));
    requested=false;menu_input::HandleMessage(applyMessage);
    assert(!relative && menu_input::Released());
    runtime_diagnostics::bypass=true;requested=true;accumulatedX=7.f;
    assert(InterceptRead(&x,&y)==1 && x==7.f);
    runtime_diagnostics::bypass=false;requested=false;
    assert(menu_input::Disable());
    std::cout << "PASS: menu motion isolation, transition draining, warp handling, mode restoration and retry\n";
}
