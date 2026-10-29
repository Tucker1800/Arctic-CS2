#include "base_menu.cpp"
#include "CArcticMenu.hpp"
#include "AppActions.hpp"
#include "imgui_internal.h"
#include <cassert>
#include <iostream>
int main() {
    ImGui::CreateContext();
    auto& io=ImGui::GetIO(); io.IniFilename=nullptr;
    io.Fonts->AddFontDefault();
    ConfigureArcticMenuFonts(io.Fonts->Fonts[0], nullptr);
    unsigned char* pixels; int w,h; io.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);
    int frames=0;
    for (auto size : {ImVec2(1920,1080),ImVec2(1280,720),ImVec2(800,600),ImVec2(480,320)}) {
        io.DisplaySize=size; io.DeltaTime=1.f/60;
        for (int tab=0;tab<5;++tab) {
            activeTab=tab;
            for(int i=0;i<6;++i) {
                ImGui::NewFrame(); GetArcticMenu()->OnRenderMenu(); ImGui::Render();
                assert(ImGui::GetDrawData()->TotalVtxCount>0);
                ArcticMenuBounds bounds; assert(GetArcticMenuBounds(bounds));
                assert(bounds.width<=size.x && bounds.height<=size.y);
                if(size.x>=1120 && size.y>=740) { assert(bounds.width==1100); assert(bounds.height==720); }
                assert(bounds.x>=0 && bounds.y>=0);
                assert(bounds.x+bounds.width<=size.x+1 && bounds.y+bounds.height<=size.y+1);
                ++frames;
            }
        }
    }
    // Drive the adapter's minimize and exit controls using actual mouse events.
    io.DisplaySize=ImVec2(1280,800);
    bool visible=true;
    auto frame=[&]() { ImGui::NewFrame(); GetArcticMenu()->OnRenderMenu(&visible); ImGui::Render(); };
    frame(); frame();
    auto click=[&](float x,float y) {
        auto* window=ImGui::FindWindowByName("##ArcticPreview");
        io.AddMousePosEvent(window->Pos.x+x*1.f,window->Pos.y+y*1.f);
        frame(); io.AddMouseButtonEvent(0,true); frame();
        io.AddMouseButtonEvent(0,false); frame();
    };
    // Exercise navigation with real ImGui pointer events, not direct tab changes.
    for (int tab=0; tab<5; ++tab) {
        click(100, 158.f + tab*54.f);
        assert(activeTab==tab);
    }
    click(1010,30); assert(!visible);
    visible=true; frame(); click(1060,30); assert(ExitRequested());
    ImGui::DestroyContext();
    std::cout << "PASS: " << frames << " frames, all five tabs at four sizes; minimize and exit adapter actions\n";
}
