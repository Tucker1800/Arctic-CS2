#include "Particles.h"
#include <cmath>
#include <algorithm>
void particles::Draw(ImDrawList* draw,ImVec2 a,ImVec2 b,int style,float radius,float speed,ImU32 color,double seconds,float phase){
 if(!draw||!std::isfinite(a.x)||!std::isfinite(a.y)||!std::isfinite(b.x)||!std::isfinite(b.y)||b.x<=a.x||b.y<=a.y||!std::isfinite(seconds)||!std::isfinite(radius)||!std::isfinite(speed))return;
 radius=std::clamp(radius,2.f,30.f);speed=std::clamp(speed,0.f,2.f);style=std::clamp(style,0,3);
 const float time=float(std::fmod(seconds*speed,1000.0))+phase;
 for(int anchor=0;anchor<3;++anchor)for(int i=0;i<6;++i){
  const float t=time+i*1.04719755f+anchor*1.7f;
  const ImVec2 p((a.x+b.x)*.5f+std::cos(t)*((b.x-a.x)*.55f+radius),a.y+(b.y-a.y)*(.12f+anchor*.34f)+std::sin(t)*radius);
  const float size=1.5f+std::sin(t*2)*.5f;
  if(style==0){draw->AddCircleFilled(p,size,color,8);draw->AddLine({p.x-3,p.y},{p.x+3,p.y},color);}
  else if(style==1){auto c=ImGui::ColorConvertU32ToFloat4(color);for(int ring=3;ring>0;--ring){auto glow=c;glow.w*=.08f;draw->AddCircleFilled(p,ring*3.f,ImGui::ColorConvertFloat4ToU32(glow),16);}draw->AddCircleFilled(p,size,color,12);}
  else if(style==2){draw->AddLine(p,{p.x+std::sin(t*3)*9,p.y+6},color,1.2f);draw->AddLine({p.x+std::sin(t*3)*9,p.y+6},{p.x+4,p.y+12},color,1.2f);}
  else {draw->AddQuadFilled({p.x,p.y-4},{p.x+2,p.y},{p.x,p.y+4},{p.x-2,p.y},color);}
 }
}
