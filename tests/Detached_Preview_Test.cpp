#include "src/menu/Base_Menu.cpp"
#include "imgui_internal.h"
#include <cassert>
#include <cstdio>
int main() {
 ImGui::CreateContext(); auto& io=ImGui::GetIO(); io.DisplaySize={1400,800};io.DeltaTime=1.f/60;io.IniFilename=nullptr;
 base_ui::Configure(); unsigned char* pixels;int w,h;io.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);
 configsInitialized=true;activeTab=1;bool visible=true,stop=false;
 auto frame=[&]{ImGui::NewFrame();base_ui::Render(&visible,&stop);ImGui::Render();};frame();frame();
 assert(!ImGui::FindWindowByName("Character Preview"));
 auto* menu=ImGui::FindWindowByName("##ArcticPreview");
 io.AddMousePosEvent(menu->Pos.x+788,menu->Pos.y+96);frame();io.AddMouseButtonEvent(0,true);frame();io.AddMouseButtonEvent(0,false);frame();frame();
 auto* preview=ImGui::FindWindowByName("Character Preview");assert(preview && preview->Active);
 const ImVec2 pos=preview->Pos;assert(pos.x>=menu->Pos.x+menu->Size.x);
 ImGui::SetWindowPos(menu,ImVec2(menu->Pos.x+10,menu->Pos.y+10));
 frame();assert(preview->Pos.x==pos.x+10 && preview->Pos.y==pos.y+10);
 activeTab=0;frame();assert(preview->Active);
 visible=false;frame();assert(!preview->Active);visible=true;frame();assert(preview->Active);
 assert(preview->Pos.x==pos.x+10 && preview->Pos.y==pos.y+10);
 io.DisplaySize={800,600};frame();frame();assert(preview->Pos.x>=0 && preview->Pos.y>=0);
 io.DisplaySize={1400,800};frame();frame();
 io.AddMousePosEvent(preview->Pos.x+preview->Size.x-12,preview->Pos.y+17);frame();
 io.AddMouseButtonEvent(0,true);frame();io.AddMouseButtonEvent(0,false);frame();frame();
 assert(visible && !preview->Active);
 for(int tab=0;tab<6;++tab) {
  activeTab=tab;frame();frame();
  assert(ImGui::GetDrawData()->TotalVtxCount>0);
 }
 const float originalWidth=menu->Size.x;
 const ImVec2 corner(menu->Pos.x+menu->Size.x-8,menu->Pos.y+menu->Size.y-8);
 io.AddMousePosEvent(corner.x,corner.y);frame();
 io.AddMouseButtonEvent(0,true);frame();
 io.AddMousePosEvent(corner.x-86,corner.y-64);frame();frame();
 io.AddMouseButtonEvent(0,false);frame();
 assert(menu->Size.x==originalWidth);
 assert(std::abs(menu->Size.x/menu->Size.y-860.f/640.f)<.01f);
 ImGui::DestroyContext();std::puts("PASS: detached preview default, toggle, tab persistence, menu visibility and resolution bounds");
}
