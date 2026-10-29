#pragma once
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cfloat>

// Shared by live ESP and the menu preview; sizes stay constant at normal UI scale.
namespace esp_style {
inline void OutlinedLabel(ImDrawList* draw, ImFont* font, float size, const char* text,
                          float centreX, float y, ImU32 colour, float scale=1.f) {
    const ImVec2 measured=font->CalcTextSizeA(size,FLT_MAX,0,text);
    const ImVec2 at(std::floor(centreX-measured.x*.5f),std::floor(y));
    const ImU32 black=IM_COL32(0,0,0,255);
    draw->AddText(font,size,ImVec2(at.x-scale,at.y),black,text);
    draw->AddText(font,size,ImVec2(at.x+scale,at.y),black,text);
    draw->AddText(font,size,ImVec2(at.x,at.y-scale),black,text);
    draw->AddText(font,size,ImVec2(at.x,at.y+scale),black,text);
    draw->AddText(font,size,at,colour,text);
}
inline void Box2D(ImDrawList* draw, ImVec2 a, ImVec2 b, ImU32 colour, float scale=1.f) {
    const float corner=std::clamp(std::min((b.x-a.x)*.24f,(b.y-a.y)*.12f),4.f*scale,13.f*scale);
    draw->AddRectFilled(a,b,IM_COL32(5,12,27,13));
    draw->AddRect(ImVec2(a.x-scale,a.y-scale),ImVec2(b.x+scale,b.y+scale),IM_COL32(1,5,14,235),0,0,3*scale);
    draw->AddRect(a,b,colour,0,0,1.15f*scale);
    for(int ix=0;ix<2;++ix)for(int iy=0;iy<2;++iy) {
        const float x=ix?b.x:a.x,y=iy?b.y:a.y,sx=ix?-1.f:1.f,sy=iy?-1.f:1.f;
        draw->AddLine(ImVec2(x,y),ImVec2(x+sx*corner,y),IM_COL32(0,0,0,255),1.75f*scale);
        draw->AddLine(ImVec2(x,y),ImVec2(x,y+sy*corner),IM_COL32(0,0,0,255),1.75f*scale);
    }
}
inline void HealthBar(ImDrawList* draw, ImVec2 a, ImVec2 b, float health, ImU32 colour,float scale=1.f) {
    const float x=a.x-7*scale,w=3*scale,h=(b.y-a.y)*std::clamp(health/100.f,0.f,1.f);
    draw->AddRectFilled(ImVec2(x-scale,a.y-scale),ImVec2(x+w+scale,b.y+scale),IM_COL32(1,6,17,225),scale);
    draw->AddRectFilled(ImVec2(x,a.y),ImVec2(x+w,b.y),IM_COL32(36,48,71,185));
    draw->AddRectFilled(ImVec2(x,b.y-h),ImVec2(x+w,b.y),colour);
}
inline void NameTag(ImDrawList* draw, ImFont* font, float size, const char* text,float centreX,
                    float top, ImU32 colour,float scale=1.f) {
    const ImVec2 measured=font->CalcTextSizeA(size,FLT_MAX,0,text);
    const float width=measured.x+14*scale,height=size+7*scale;
    const ImVec2 at(std::floor(centreX-width*.5f),std::floor(top-height-7*scale));
    draw->AddRectFilled(at,ImVec2(at.x+width,at.y+height),IM_COL32(6,16,37,218),4*scale);
    draw->AddRect(at,ImVec2(at.x+width,at.y+height),IM_COL32(66,101,194,185),4*scale);
    OutlinedLabel(draw,font,size,text,centreX,at.y+3*scale,colour,scale);
}
}
