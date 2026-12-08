#include "src/menu/Base_Menu.cpp"
#include "imgui_internal.h"
#include "src/menu/MenuFonts.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
namespace skin_runtime {CurrentItem Current(){return {};}std::uint16_t DefinitionIndex(const std::string&){return 0;}}
ImGuiWindow* window(const char* id,bool body=false) {
 for(auto* w:ImGui::GetCurrentContext()->Windows)
  if(w->Active&&std::strstr(w->Name,id)&&(std::strstr(w->Name,"##panelBody")!=nullptr)==body)return w;
 return nullptr;
}
int main() {
 setenv("ARCTIC_PAGE","legit",1);setenv("ARCTIC_CONFIG_DIR","/tmp/arctic-movement-layout-tests",1);
 ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.DisplaySize={1240,720};io.DeltaTime=1.f/60;
 io.BackendFlags|=ImGuiBackendFlags_RendererHasTextures;io.FontDefault=arctic_presentation::LoadMenuFont(18.f);
 base_ui::SetTitleFont(arctic_presentation::LoadMenuFont(20.f));base_ui::Configure();
 arctic_menu::aimProfiles.global.aim.enabled=true;
 bool visible=true,quit=false;auto frame=[&]{ImGui::NewFrame();base_ui::Render(&visible,&quit);ImGui::Render();};
 auto frames=[&]{for(int i=0;i<20;++i)frame();};
 auto click=[&](ImVec2 at){io.AddMousePosEvent(at.x,at.y);frame();io.AddMouseButtonEvent(0,true);frame();io.AddMouseButtonEvent(0,false);frame();frames();};
 frames();const auto saved=arctic_settings::CaptureConfig()["settings"];
 auto* root=window("##ArcticPreview");assert(root);
 const float compactWidth=root->Size.x;
 auto* recoil=window("##legitRecoil",true);assert(recoil);
 auto* aim=window("##aimGeneral");auto* aimBody=window("##aimGeneral",true);
 const float legitInset=aimBody->Pos.x-aim->Pos.x;
 const float legitContentWidth=aimBody->ContentRegionRect.GetWidth();
 const ImVec2 movementButton{recoil->Pos.x+recoil->Size.x*.5f,
  recoil->Pos.y+arctic_controls::Grid((ui::ROW_H-ui::TOGGLE_H)*.5f)+arctic_ui::DropdownHeight()*.5f};
 click(movementButton);
 auto* movement=window("##aimMovementPanel");assert(movement);
 assert(movement->Flags&ImGuiWindowFlags_ChildWindow);
 assert(root->Size.x>compactWidth);
 assert(!ImGui::FindWindowByName("###AimMovementPanel"));
 const ImVec2 movementPos=movement->Pos,movementSize=movement->Size;
 auto* movementBody=window("##aimMovementPanel",true);assert(movementBody&&movementBody->ScrollMax.y>0);
 recoil=window("##legitRecoil",true);
 click({recoil->Pos.x+recoil->Size.x*.5f,
  recoil->Pos.y+arctic_controls::Grid((ui::ROW_H-ui::TOGGLE_H)*.5f)+arctic_ui::DropdownHeight()*.5f});
 assert(!window("##aimMovementPanel")&&std::abs(root->Size.x-compactWidth)<1);
 activeTab=1;visualSubtab=0;frames();
 const float scale=root->Size.y/832.f;
 const ImVec2 origin{root->Pos.x+96.f*scale,root->Pos.y};
 click({origin.x+(1140.f-165.f-32.f+82.5f)*scale,origin.y+121.f*scale});
 auto* preview=window("##playerPreview");assert(preview);
 assert(std::abs(preview->Pos.x-movementPos.x)<1 && std::abs(preview->Pos.y-movementPos.y)<1);
 assert(std::abs(preview->Size.x-movementSize.x)<1 && std::abs(preview->Size.y-movementSize.y)<1);
 activeTab=7;frames();auto* rage=window("##rageAimAssist");auto* rageBody=window("##rageAimAssist",true);
 assert(rage&&rageBody&&std::abs(rageBody->Pos.x-rage->Pos.x-legitInset)<1);
 assert(std::abs(rageBody->ContentRegionRect.GetWidth()-legitContentWidth)<1);
 assert(arctic_settings::CaptureConfig()["settings"]==saved);
 ImGui::DestroyContext();std::cout<<"PASS: click-to-expand child panel, exact ESP preview geometry, close restoration and matching Rage/Legit padding\n";
}
