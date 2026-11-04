#pragma once
#include "EspVisualStyle.hpp"
#include <cstdio>

// Adapted from NOSENSE's MIT-licensed player_esp.cpp drawing options.
// Copyright (c) 2026 NOSENSE contributors. See Licenses/NOSENSE-MIT.txt.
namespace visual_enhancements {
inline bool RectValid(ImVec2 a,ImVec2 b){return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(b.x)&&std::isfinite(b.y)&&b.x>a.x&&b.y>a.y&&std::abs(a.x)<1.e6f&&std::abs(a.y)<1.e6f&&std::abs(b.x)<1.e6f&&std::abs(b.y)<1.e6f;}
inline ImU32 Shade(ImU32 color,float factor){auto c=ImGui::ColorConvertU32ToFloat4(color);c.x*=factor;c.y*=factor;c.z*=factor;return ImGui::ColorConvertFloat4ToU32(c);}
inline void Box(ImDrawList* draw,ImVec2 a,ImVec2 b,ImU32 color,int style,float scale=1.f,ImU32 fill=0){
    if(!draw || !RectValid(a,b) || !std::isfinite(scale) || scale<=0)return;
    const float radius=style==2?std::min({6.f*scale,(b.x-a.x)*.2f,(b.y-a.y)*.2f}):0.f;
    if(fill&IM_COL32_A_MASK)draw->AddRectFilled(a,b,fill,radius);
    if(style==0){draw->AddRect(a,b,color,0,0,1.15f*scale);return;}
    if(style==2){
        const float rounding=std::min({6.f*scale,(b.x-a.x)*.2f,(b.y-a.y)*.2f});
        draw->AddRect(a,b,IM_COL32(0,0,0,220),rounding,0,3.f*scale);
        draw->AddRect(a,b,color,rounding,0,1.15f*scale);return;
    }
    const float x=(b.x-a.x)*.18f,y=(b.y-a.y)*.18f;
    for(int ix=0;ix<2;++ix)for(int iy=0;iy<2;++iy){
        const ImVec2 corner(ix?b.x:a.x,iy?b.y:a.y);
        const ImVec2 horizontal(corner.x+(ix?-x:x),corner.y),vertical(corner.x,corner.y+(iy?-y:y));
        draw->AddLine(corner,horizontal,IM_COL32(0,0,0,220),3.f*scale);
        draw->AddLine(corner,vertical,IM_COL32(0,0,0,220),3.f*scale);
        draw->AddLine(corner,horizontal,color,1.15f*scale);
        draw->AddLine(corner,vertical,color,1.15f*scale);
    }
}
inline void Bar(ImDrawList* draw,ImVec2 a,ImVec2 b,float ratio,bool vertical,ImU32 color,int style,float scale=1.f){
    if(!draw || !RectValid(a,b) || !std::isfinite(ratio) || !std::isfinite(scale) || scale<=0)return;
    ratio=std::clamp(ratio,0.f,1.f);
    draw->AddRectFilled({a.x-scale,a.y-scale},{b.x+scale,b.y+scale},IM_COL32(1,6,17,225),scale);
    draw->AddRectFilled(a,b,IM_COL32(36,48,71,185));
    if(ratio<=0)return;
    const float length=vertical?b.y-a.y:b.x-a.x;
    if(style==2){
        const int cells=int(std::clamp(length/(4.f*scale),1.f,10.f));
        const float step=length/cells,gap=cells>1?std::min(scale,step*.2f):0.f;
        for(int i=0;i<cells;++i){
            const float fill=std::clamp(ratio*cells-i,0.f,1.f);if(fill<=0)break;
            const float start=i*step,end=start+(step-gap)*fill;
            if(vertical)draw->AddRectFilled({a.x,b.y-end},{b.x,b.y-start},color);
            else draw->AddRectFilled({a.x+start,a.y},{a.x+end,b.y},color);
        }
    }else{
        ImVec2 start=a,end=b;
        if(vertical)start.y=b.y-length*ratio;else end.x=a.x+length*ratio;
        if(style==1){const ImU32 dim=Shade(color,.4f);draw->AddRectFilledMultiColor(start,end,vertical?color:dim,color,vertical?dim:color,dim);}
        else draw->AddRectFilled(start,end,color);
    }
}
inline void Health(ImDrawList* draw,ImVec2 a,ImVec2 b,int health,ImU32 color,int style,bool number,float scale=1.f){
    if(!draw || !RectValid(a,b) || !std::isfinite(scale) || scale<=0)return;
    Bar(draw,{a.x-7*scale,a.y},{a.x-4*scale,b.y},health/100.f,true,color,style,scale);
    if(number){
        char text[12];std::snprintf(text,sizeof(text),"%d",std::clamp(health,0,100));
        auto* font=ImGui::GetFont();const float size=10*scale;
        const float width=font->CalcTextSizeA(size,FLT_MAX,0,text).x;
        const float y=std::clamp(b.y-(b.y-a.y)*std::clamp(health/100.f,0.f,1.f),a.y,std::max(a.y,b.y-size));
        esp_style::OutlinedLabel(draw,font,size,text,a.x-11*scale-width*.5f,y,color,scale);
    }
}
inline void Armor(ImDrawList* draw,ImVec2 a,ImVec2 b,int armor,ImU32 color,int style,bool number,float scale=1.f){
    if(!draw || !RectValid(a,b) || !std::isfinite(scale) || scale<=0)return;
    Bar(draw,{a.x,b.y+3*scale},{b.x,b.y+6*scale},armor/100.f,false,color,style,scale);
    if(number){char text[12];std::snprintf(text,sizeof(text),"%d",std::clamp(armor,0,100));
        auto* font=ImGui::GetFont();const float size=10*scale,width=font->CalcTextSizeA(size,FLT_MAX,0,text).x;
        esp_style::OutlinedLabel(draw,font,size,text,b.x+5*scale+width*.5f,b.y,color,scale);
    }
}
inline void Line(ImDrawList* draw,ImVec2 a,ImVec2 b,ImU32 color,int style,float thickness=1.5f,float scale=1.f){
    if(!draw || !std::isfinite(a.x)||!std::isfinite(a.y)||!std::isfinite(b.x)||!std::isfinite(b.y)||!std::isfinite(scale)||scale<=0)return;
    if(style==0){draw->AddLine(a,b,color,thickness*scale);return;}
    const float dx=b.x-a.x,dy=b.y-a.y,length=std::hypot(dx,dy);
    if(!std::isfinite(length)||length<.01f)return;
    const float step=std::max(10.f*scale,length/4096.f),dash=step*.6f;
    for(float start=0;start<length;start+=step){const float end=std::min(start+dash,length);
        draw->AddLine({a.x+dx*start/length,a.y+dy*start/length},{a.x+dx*end/length,a.y+dy*end/length},color,thickness*scale);
    }
}
}
