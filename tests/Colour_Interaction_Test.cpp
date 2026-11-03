#include "imgui.h"
#include "imgui_internal.h"
#include "src/menu/Base_Menu.cpp"
#include <cassert>
#include <cstdio>
namespace catalogue_images {
void SetMetalDevice(void*) {}
ImTextureID Get(const char*) {return ImTextureID();}
ImTextureID GetLocalPreview() {return ImTextureID();}
ImTextureID GetESPPreview() {return ImTextureID(1);}
ImTextureID GetESPPreviewMask() {return ImTextureID(1);}
ImTextureID GetVisualsCharacter() {return ImTextureID(1);}
ImTextureID GetVisualsCharacterMask() {return ImTextureID(1);}
ImTextureID GetMenuHeader() {return ImTextureID();}
bool GetSize(const char*,float*,float*) {return false;}
void Shutdown() {}
}
void frame(){ImGui::NewFrame();bool visible=true,stop=false;base_ui::Render(&visible,&stop);ImGui::Render();}
void click(float x,float y){auto& io=ImGui::GetIO();io.AddMousePosEvent(x,y);frame();io.AddMouseButtonEvent(0,true);frame();io.AddMouseButtonEvent(0,false);frame();frame();}
int main(){
    configsInitialized=true;ResetValues();activeTab=1;
    ImGui::CreateContext();auto& io=ImGui::GetIO();io.DisplaySize=ImVec2(1280,800);io.DeltaTime=1.f/60;io.IniFilename=nullptr;
    base_ui::Configure();unsigned char* pixels;int w,h;io.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);
    frame();frame();auto* menu=ImGui::FindWindowByName("##ArcticPreview");assert(menu);const ImVec2 origin=menu->Pos;
    click(origin.x+371,origin.y+283);assert(ImGui::GetCurrentContext()->OpenPopupStack.empty());
    espEnabled=true;frame();frame();
    for(bool enabled:{false,true}) {
        espLeft[1]=enabled;const auto before=espPalette.name;
        click(origin.x+371,origin.y+283);
        auto& stack=ImGui::GetCurrentContext()->OpenPopupStack;assert(!stack.empty());
        auto* popup=stack.back().Window;assert(popup && popup->Active);
        click(popup->Pos.x+50,popup->Pos.y+(enabled?110:80));
        assert(before.x!=espPalette.name.x || before.y!=espPalette.name.y || before.z!=espPalette.name.z);
        assert(espLeft[1]==enabled); // Editing a colour must never enable or disable a feature.
        io.AddKeyEvent(ImGuiKey_Escape,true);frame();io.AddKeyEvent(ImGuiKey_Escape,false);frame();
        click(origin.x+200,origin.y+80);frame();assert(stack.empty());
        const auto live=base_ui::GetLiveEspSettings();assert(live.name==enabled);
        assert(live.nameColour==ImGui::ColorConvertFloat4ToU32(espPalette.name));
    }
    ResetValues();assert(!espEnabled && !espLeft[0] && !chamsBehindWalls && chamsMode==0);
    ImGui::DestroyContext();std::puts("PASS: colour picker master gating, RGB editing, live colour mapping and unchanged feature toggles");
}
