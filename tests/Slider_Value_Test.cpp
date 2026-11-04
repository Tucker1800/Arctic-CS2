#include "src/menu/ArcticUiControls.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
int main(){
 ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.DisplaySize={500,300};io.DeltaTime=1.f/60;
 unsigned char* pixels;int w,h;io.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);
 float value=5,percent=.5f;int integer=10;bool disabled=false;
 auto frame=[&]{ImGui::NewFrame();ImGui::SetNextWindowPos({0,0});ImGui::SetNextWindowSize({400,250});ImGui::Begin("test",nullptr,ImGuiWindowFlags_NoDecoration);
  char number[32];std::snprintf(number,sizeof(number),"%.2f",value);ImGui::BeginDisabled(disabled);
  arctic_ui::SliderValue("float",number,{240,20},1,IM_COL32_WHITE,&value,1.f,10.f);ImGui::EndDisabled();
  std::snprintf(number,sizeof(number),"%d",integer);arctic_ui::SliderValue("integer",number,{240,60},1,IM_COL32_WHITE,&integer,0,100);
  std::snprintf(number,sizeof(number),"%.2f%%",percent*100);arctic_ui::SliderValue("percent",number,{240,100},1,IM_COL32_WHITE,&percent,0.f,1.f,100.f);
  ImGui::SetCursorScreenPos({20,150});ImGui::Button("Other");ImGui::End();ImGui::Render();};
 auto click=[&](float y){io.AddMousePosEvent(200,y);frame();io.AddMouseButtonEvent(0,true);frame();io.AddMouseButtonEvent(0,false);frame();};
 auto edit=[&](float y,const char* text){std::fprintf(stderr,"Editing %s at %.0f\n",text,y);for(int i=0;i<25;++i)frame();click(y);click(y);frame();frame();assert(arctic_ui::scalarEditor.id);io.AddInputCharactersUTF8(text);frame();};
 auto key=[&](ImGuiKey k){io.AddKeyEvent(k,true);frame();io.AddKeyEvent(k,false);frame();};
 frame();frame();edit(25,"3.75");key(ImGuiKey_Enter);assert(std::abs(value-3.75f)<.0001f);
 edit(25,"20.5");key(ImGuiKey_Enter);assert(value==10);
 edit(25,"4.5");key(ImGuiKey_Escape);assert(value==10);
 edit(25,"7.25");io.AddMousePosEvent(40,160);frame();io.AddMouseButtonEvent(0,true);frame();io.AddMouseButtonEvent(0,false);frame();assert(value==7.25f);
 edit(25,"1e999");key(ImGuiKey_Enter);assert(value==7.25f);
 edit(65,"12.5");key(ImGuiKey_Enter);assert(integer==10);
 edit(65,"42");key(ImGuiKey_Enter);assert(integer==42);
 edit(105,"12.5");key(ImGuiKey_Enter);assert(std::abs(percent-.125f)<.0001f);
 edit(25,"2.5");value=9;frame();assert(value==9 && !arctic_ui::scalarEditor.id);
 disabled=true;click(25);click(25);frame();assert(!arctic_ui::scalarEditor.id && value==9);
 ImGui::DestroyContext();std::puts("PASS: double-click value editing, decimals, Enter/Escape/click-away, bounds, integers, opacity percentages and disabled controls");
}
