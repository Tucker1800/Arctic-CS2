#include "ChamsMaterials.hpp"
#include "Particles.h"
#include <cmath>
#include <cassert>
#include <cstdio>
int main(){
 for(int style=4;style<=chams_presets::Count;++style){
  auto visible=chams_presets::Source(style,false),hidden=chams_presets::Source(style,true);
  assert(!visible.empty()&&!hidden.empty());
  for(const char* flag:{"F_DISABLE_Z_BUFFERING","F_DISABLE_Z_WRITE","F_IGNOREZ"}){
   for(const auto& source:{visible,hidden})assert(source.find(flag)!=std::string::npos);
   auto pos=hidden.find('=',hidden.find(flag));pos=hidden.find_first_not_of(" \t",pos+1);assert(hidden[pos]=='1');
   pos=visible.find('=',visible.find(flag));pos=visible.find_first_not_of(" \t",pos+1);assert(visible[pos]=='0');
  }
 }
 assert(chams_presets::Source(13,false).empty());
 ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.DisplaySize={800,600};io.DeltaTime=1.f/60;
 unsigned char* pixels;int w,h;io.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);ImGui::NewFrame();
 auto* draw=ImGui::GetBackgroundDrawList();
 for(int style=0;style<4;++style){int before=draw->VtxBuffer.Size;particles::Draw(draw,{100,100},{200,400},style,9,.4f,IM_COL32_WHITE,2);assert(draw->VtxBuffer.Size>before);}
 int before=draw->VtxBuffer.Size;particles::Draw(draw,{NAN,100},{200,400},0,9,.4f,IM_COL32_WHITE,2);assert(draw->VtxBuffer.Size==before);
 ImGui::Render();ImGui::DestroyContext();std::puts("PASS: added Chams presets/depth variants and four bounded overlay particle styles");
}
