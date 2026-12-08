#include "src/menu/Base_Menu.cpp"
#include "imgui_internal.h"
#include "src/menu/MenuFonts.hpp"
#include <cassert>
#include <iostream>
namespace skin_runtime {CurrentItem Current(){return {};}std::uint16_t DefinitionIndex(const std::string&){return 0;}}
ImGuiWindow* findWindow(const char* id, bool body=false) {
 for(auto* w:ImGui::GetCurrentContext()->Windows)
  if(w->Active && std::strstr(w->Name,id) && (std::strstr(w->Name,"##panelBody")!=nullptr)==body) return w;
 return nullptr;
}
int main() {
 setenv("ARCTIC_PAGE","legit",1);setenv("ARCTIC_CONFIG_DIR","/tmp/arctic-legit-ui-tests",1);
 ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.DisplaySize={1240,720};io.DeltaTime=1.f/60;
 io.BackendFlags|=ImGuiBackendFlags_RendererHasTextures;io.FontDefault=arctic_presentation::LoadMenuFont(18.f);
 base_ui::SetTitleFont(arctic_presentation::LoadMenuFont(20.f));base_ui::Configure();
 bool visible=true,quit=false;auto frame=[&]{ImGui::NewFrame();base_ui::Render(&visible,&quit);ImGui::Render();};
 for(int i=0;i<15;++i)frame();
 const auto before=arctic_settings::CaptureConfig();
 auto* aim=findWindow("##aimGeneral");auto* smooth=findWindow("##legitSmoothing");
 auto* fov=findWindow("##legitFov");auto* recoil=findWindow("##legitRecoil");
 assert(aim&&smooth&&fov&&recoil);
 assert(aim->Size.x==smooth->Size.x && aim->Size.y==smooth->Size.y);
 assert(fov->Size.x==recoil->Size.x && fov->Pos.y==recoil->Pos.y);
 assert(aim->Pos.y==smooth->Pos.y);
 aimConfigScope=1;aimConfigCategory=2;frame();assert(aimConfigScope==0);
 aimProfiles.globalOverride=true;aimProfiles.Enable(2,true);aimConfigScope=1;
 for(int i=0;i<5;++i)frame();
 assert(aimProfiles.categories[2].enabled);
 auto* page=findWindow("##legitPage");assert(page&&page->ScrollMax.y>0);
 ImGui::SetScrollY(page,page->ScrollMax.y);for(int i=0;i<5;++i)frame();
 auto* trigger=findWindow("##triggerbot");assert(trigger&&trigger->Size.x>aim->Size.x*1.9f);
 assert(trigger->Pos.y>=page->Pos.y && trigger->Pos.y+trigger->Size.y<=page->Pos.y+page->Size.y+1);
 aimProfiles.globalOverride=false;aimProfiles.categories={};aimConfigScope=0;
 assert(arctic_settings::CaptureConfig()["settings"]==before["settings"]);
 // Every other CS2 page must retain balanced ImGui scopes and positive cards.
 for(int tab=1;tab<8;++tab) {
  activeTab=tab;for(int i=0;i<4;++i)frame();
  for(auto* window:ImGui::GetCurrentContext()->Windows)
   if(window->Active) assert(window->Size.x>0 && window->Size.y>0);
 }
 ImGui::DestroyContext();std::cout<<"PASS: aligned Legit cards, gated categories, full-width Triggerbot and unchanged settings\n";
}
