#include "src/visuals/chams/ChamsMaterials.hpp"
#include <cassert>
#include <cstdio>
int main(){
 for(int style:{5,6,8}){
  auto visible=chams_presets::Source(style,false),hidden=chams_presets::Source(style,true);
  assert(!visible.empty()&&!hidden.empty());
  for(const char* flag:{"F_DISABLE_Z_BUFFERING","F_DISABLE_Z_WRITE","F_IGNOREZ"}){
   for(const auto& source:{visible,hidden})assert(source.find(flag)!=std::string::npos);
   auto pos=hidden.find('=',hidden.find(flag));pos=hidden.find_first_not_of(" \t",pos+1);assert(hidden[pos]=='1');
   pos=visible.find('=',visible.find(flag));pos=visible.find_first_not_of(" \t",pos+1);assert(visible[pos]=='0');
  }
 }
 assert(chams_presets::Source(13,false).empty());
 for(int style:{2,4,7,9,10,11,12}){
  assert(!chams_presets::IsEnabledStyle(style));
  assert(chams_presets::Source(style,false).empty());
  assert(chams_presets::Source(style,true).empty());
 }
 std::puts("PASS: remaining Chams presets and depth variants");
}
