#pragma once
#include "imgui.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <cfloat>

// Shared by live ESP and the menu preview; sizes stay constant at normal UI scale.
namespace esp_style {
// Fill the projected cuboid silhouette once, so overlapping faces do not
// multiply opacity. Reject partial/invalid projections at the near plane.
inline bool FillBox3D(ImDrawList* draw,const ImVec2* corners,const bool* valid,ImU32 colour) {
    std::array<ImVec2,8> points;
    for(int i=0;i<8;++i) {
        if(!valid[i] || !std::isfinite(corners[i].x) || !std::isfinite(corners[i].y))return false;
        points[i]=corners[i];
    }
    std::sort(points.begin(),points.end(),[](const ImVec2& a,const ImVec2& b){return a.x<b.x || (a.x==b.x && a.y<b.y);});
    const int count=int(std::unique(points.begin(),points.end(),[](const ImVec2& a,const ImVec2& b){return a.x==b.x && a.y==b.y;})-points.begin());
    if(count<3)return false;
    auto cross=[](ImVec2 a,ImVec2 b,ImVec2 c){return (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);};
    std::array<ImVec2,16> hull;int n=0;
    for(int i=0;i<count;++i) {
        while(n>=2 && cross(hull[n-2],hull[n-1],points[i])<=0)--n;
        hull[n++]=points[i];
    }
    const int lower=n+1;
    for(int i=count-2;i>=0;--i) {
        while(n>=lower && cross(hull[n-2],hull[n-1],points[i])<=0)--n;
        hull[n++]=points[i];
    }
    if(--n<3)return false;
    draw->AddConvexPolyFilled(hull.data(),n,colour);return true;
}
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
// World entity labels use the same navy plate, border, spacing and outline
// as the player NameTag. Unsupported font glyphs gracefully fall back to text.
// mode: 0 = Off, 1 = Text, 2 = Icons.  chicken is drawn without a font glyph.
inline void WorldTag(ImDrawList* draw, ImFont* textFont, float textSize,
                     const char* text, float centreX, float top, ImU32 colour,
                     int mode, ImFont* iconFont, char glyph, bool chicken,
                     float scale=1.f) {
    if (!draw || !textFont || !text || mode==0) return;
    const float iconSize = 18.f*scale;
    const char symbol[2] = {glyph, 0};
    const bool fontIcon = mode==2 && !chicken && glyph && iconFont &&
        iconFont->IsGlyphInFont(static_cast<ImWchar>(static_cast<unsigned char>(glyph)));
    const bool chickenIcon = mode==2 && chicken;
    const float contentWidth = chickenIcon ? 22.f*scale : fontIcon
        ? iconFont->CalcTextSizeA(iconSize,FLT_MAX,0.f,symbol).x
        : textFont->CalcTextSizeA(textSize,FLT_MAX,0.f,text).x;
    const float width=contentWidth+14.f*scale;
    const float height=(fontIcon || chickenIcon)
        ? std::max(textSize+7.f*scale,iconSize+5.f*scale) : textSize+7.f*scale;
    const ImVec2 at(std::floor(centreX-width*.5f),std::floor(top-height-7.f*scale));
    draw->AddRectFilled(at,ImVec2(at.x+width,at.y+height),IM_COL32(6,16,37,218),4.f*scale);
    draw->AddRect(at,ImVec2(at.x+width,at.y+height),IM_COL32(66,101,194,185),4.f*scale);
    if (chickenIcon) {
        // Simple stylised chicken silhouette: body, neck/head, beak, tail, feet.
        const float x=centreX, y=at.y+height*.5f, k=scale;
        draw->AddCircleFilled(ImVec2(x-1*k,y+2*k),6*k,colour,20);
        draw->AddCircleFilled(ImVec2(x+5*k,y-4*k),3.5f*k,colour,16);
        draw->AddTriangleFilled(ImVec2(x+7*k,y-4*k),ImVec2(x+11*k,y-2*k),ImVec2(x+7*k,y-1*k),colour);
        draw->AddTriangleFilled(ImVec2(x-6*k,y+1*k),ImVec2(x-10*k,y-4*k),ImVec2(x-9*k,y+4*k),colour);
        draw->AddLine(ImVec2(x-3*k,y+7*k),ImVec2(x-3*k,y+10*k),colour,1.5f*k);
        draw->AddLine(ImVec2(x+2*k,y+7*k),ImVec2(x+2*k,y+10*k),colour,1.5f*k);
        draw->AddCircleFilled(ImVec2(x+6*k,y-5*k),.8f*k,IM_COL32(6,16,37,255),8);
    } else if (fontIcon) {
        const ImVec2 measured=iconFont->CalcTextSizeA(iconSize,FLT_MAX,0.f,symbol);
        const ImVec2 pos(std::floor(centreX-measured.x*.5f),std::floor(at.y+(height-measured.y)*.5f));
        draw->AddText(iconFont,iconSize,ImVec2(pos.x+scale,pos.y+scale),IM_COL32(0,0,0,255),symbol);
        draw->AddText(iconFont,iconSize,pos,colour,symbol);
    } else {
        OutlinedLabel(draw,textFont,textSize,text,centreX,at.y+(height-textSize)*.5f,colour,scale);
    }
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
