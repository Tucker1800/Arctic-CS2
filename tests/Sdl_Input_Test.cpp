#include "../src/runtime/SdlMenuInput.hpp"
#include "../third_party/minhook/include/MinHook.h"
#include <cstdio>
LRESULT CALLBACK Proc(HWND h,UINT m,WPARAM w,LPARAM l){return menu_input::HandleMessage(m)?0:DefWindowProcW(h,m,w,l);}
int main(){
    auto fixture=LoadLibraryW(L"SDL3.dll");if(!fixture) return 1;
    auto get=reinterpret_cast<bool(*)(void*)>(GetProcAddress(fixture,"SDL_GetWindowRelativeMouseMode"));
    auto set=reinterpret_cast<bool(*)(void*,bool)>(GetProcAddress(fixture,"SDL_SetWindowRelativeMouseMode"));
    auto wrong=reinterpret_cast<unsigned(*)()>(GetProcAddress(fixture,"TestWrongThread"));
    if(!get || !set || !wrong || MH_Initialize()!=MH_OK || !menu_input::Install()) return 2;
    WNDCLASSW cls{};cls.hInstance=GetModuleHandleW(nullptr);cls.lpfnWndProc=Proc;cls.lpszClassName=L"ArcticInputTest";
    RegisterClassW(&cls);auto hwnd=CreateWindowW(cls.lpszClassName,L"",0,0,0,0,0,HWND_MESSAGE,nullptr,cls.hInstance,nullptr);
    auto pump=[] {MSG m{};while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);}};
    menu_input::Request(hwnd,true);pump();
    if(get(nullptr) || menu_input::Released()) return 3;
    set(reinterpret_cast<void*>(1),true);
    if(get(nullptr)) return 4;
    menu_input::Request(hwnd,false);pump();
    if(!get(nullptr) || !menu_input::Released() || wrong()) return 5;
    menu_input::Request(hwnd,true);pump();
    set(reinterpret_cast<void*>(1),false);
    menu_input::Request(hwnd,false);pump();
    if(get(nullptr)) return 6;
    menu_input::Disable();MH_Uninitialize();DestroyWindow(hwnd);UnregisterClassW(cls.lpszClassName,cls.hInstance);
    std::puts("PASS: SDL release, suppression, restore latest game mode, all on window thread");
}
