#pragma once
#include "imgui.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <cfloat>
#include <cstdio>

// Shared by live ESP and the menu preview.
namespace esp_style {
inline ImFont* mediumFont = nullptr;
inline ImFont* semiBoldFont = nullptr;
inline ImFont* LabelFont(bool bold = false) {
    ImFont* font = bold ? semiBoldFont : mediumFont;
    return font ? font : ImGui::GetFont();
}
inline constexpr float PlayerLabelSize = 10.f;
inline constexpr float WeaponIconSize = 13.f;
// Smoothly grow labels from 9px to 18px at the default user scale.
// Projected height avoids dependence on game-specific distance units.
inline float DynamicLabelScale(float projectedHeight) {
    if (!std::isfinite(projectedHeight)) return 1.f;
    const float t = std::clamp((projectedHeight - 60.f) / 360.f, 0.f, 1.f);
    return .9f + .9f * t * t * (3.f - 2.f * t);
}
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
    const unsigned opacity = (colour >> IM_COL32_A_SHIFT) & 255u;
    draw->AddText(font,size,{at.x+scale,at.y+scale},IM_COL32(0,0,0,opacity*3/5),text);
    draw->AddText(font,size,at,colour,text);
}
// Optional presentation-only effects; no additional game-state reads.
inline ImU32 HealthBoxColour(int health, ImU32 original) {
    const float value=std::clamp(health/100.f,0.f,1.f);
    const int red=int(255.f*std::clamp((1.f-value)*2.f,0.f,1.f));
    const int green=int(225.f*std::clamp(value*2.f,0.f,1.f));
    return IM_COL32(red,green,75,(original>>IM_COL32_A_SHIFT)&255u);
}
inline void SoftBoxGlow(ImDrawList* draw, ImVec2 a, ImVec2 b, ImU32 colour,
                        float strength, float rounding=0.f) {
    if (!draw || !(colour&IM_COL32_A_MASK) || !std::isfinite(strength) ||
        !std::isfinite(a.x) || !std::isfinite(a.y) ||
        !std::isfinite(b.x) || !std::isfinite(b.y) ||
        b.x<=a.x || b.y<=a.y) return;
    const float amount=std::clamp(strength,.1f,1.f);
    const float opacity=float((colour>>IM_COL32_A_SHIFT)&255u)/255.f;
    for(int layer=2;layer>=1;--layer) {
        const float width=layer==2?10.f:5.f;
        const unsigned alpha=unsigned(std::clamp((layer==2?26.f:48.f)*amount*opacity,0.f,255.f));
        const ImU32 tint=(colour&~IM_COL32_A_MASK)|(alpha<<IM_COL32_A_SHIFT);
        draw->AddRect(a,b,tint,rounding,0,width);
    }
}
// Direction is relative to local camera yaw (0 = directly ahead).
// The marker is clamped to a safe inset rectangle regardless of aspect ratio.
inline void OffscreenArrow(ImDrawList* draw, ImVec2 screen, float relativeYaw,
                           ImU32 colour, float size, float metres=-1.f) {
    if (!draw || !(colour&IM_COL32_A_MASK) || screen.x<100.f || screen.y<100.f ||
        !std::isfinite(relativeYaw) || !std::isfinite(size)) return;
    const float angle=std::remainder(relativeYaw,360.f)*.0174532925199433f;
    const ImVec2 direction(std::sin(angle),-std::cos(angle));
    const float icon=std::clamp(size,8.f,24.f);
    const float limitX=screen.x*.5f-icon-30.f,limitY=screen.y*.5f-icon-30.f;
    if(limitX<=0.f || limitY<=0.f)return;
    const float along=std::min(limitX/std::max(std::abs(direction.x),.0001f),
                               limitY/std::max(std::abs(direction.y),.0001f));
    const ImVec2 center(screen.x*.5f+direction.x*along,
                        screen.y*.5f+direction.y*along);
    const ImVec2 tail(center.x-direction.x*icon*.65f,center.y-direction.y*icon*.65f);
    const ImVec2 normal(-direction.y,direction.x);
    const ImVec2 tip(center.x+direction.x*icon*.85f,center.y+direction.y*icon*.85f);
    const ImVec2 left(tail.x+normal.x*icon*.58f,tail.y+normal.y*icon*.58f);
    const ImVec2 right(tail.x-normal.x*icon*.58f,tail.y-normal.y*icon*.58f);
    draw->AddTriangleFilled({tip.x+1.f,tip.y+1.f},{left.x+1.f,left.y+1.f},
                            {right.x+1.f,right.y+1.f},IM_COL32(0,0,0,160));
    draw->AddTriangleFilled(tip,left,right,colour);
    if(metres>=0.f && std::isfinite(metres)) {
        char label[24]{};
        std::snprintf(label,sizeof(label),"%.0f m",metres);
        const ImVec2 extent=ImGui::CalcTextSize(label);
        const ImVec2 at(center.x-direction.x*icon*2.2f-extent.x*.5f,
                        center.y-direction.y*icon*2.2f-extent.y*.5f);
        draw->AddText({at.x+1.f,at.y+1.f},IM_COL32(0,0,0,220),label);
        draw->AddText(at,IM_COL32_WHITE,label);
    }
}
inline void Box2D(ImDrawList* draw, ImVec2 a, ImVec2 b, ImU32 colour, float scale=1.f) {
    const float corner=std::clamp(std::min((b.x-a.x)*.24f,(b.y-a.y)*.12f),4.f*scale,13.f*scale);
    draw->AddRect(a,b,IM_COL32(0,0,0,65),0,0,2.15f*scale);
    ImVec4 shade=ImGui::ColorConvertU32ToFloat4(colour);
    shade.x*=.85f; shade.y*=.85f; shade.z*=.85f;
    const ImU32 cornerColour=ImGui::ColorConvertFloat4ToU32(shade);
    draw->AddRect(a,b,colour,0,0,1.15f*scale);
    for(int ix=0;ix<2;++ix)for(int iy=0;iy<2;++iy) {
        const float x=ix?b.x:a.x,y=iy?b.y:a.y,sx=ix?-1.f:1.f,sy=iy?-1.f:1.f;
        draw->AddLine(ImVec2(x,y),ImVec2(x+sx*corner,y),cornerColour,1.84f*scale);
        draw->AddLine(ImVec2(x,y),ImVec2(x,y+sy*corner),cornerColour,1.84f*scale);
    }
}
inline void HealthBar(ImDrawList* draw, ImVec2 a, ImVec2 b, float health, ImU32 colour,float scale=1.f) {
    const float x=a.x-7*scale,w=3*scale,h=(b.y-a.y)*std::clamp(health/100.f,0.f,1.f);
    draw->AddRectFilled(ImVec2(x-scale,a.y-scale),ImVec2(x+w+scale,b.y+scale),IM_COL32(18,18,21,210),scale);
    draw->AddRectFilled(ImVec2(x,a.y),ImVec2(x+w,b.y),IM_COL32(34,34,38,170));
    draw->AddRectFilled(ImVec2(x,b.y-h),ImVec2(x+w,b.y),colour);
}
// Weapon-only strip appearance, shared by the live renderer and preview.
inline void WeaponBadge(ImDrawList* draw, ImVec2 a, ImVec2 b, float scale, ImU32 accent) {
    if (!draw || b.x<=a.x || b.y<=a.y) return;
    draw->AddRectFilled(a,b,IM_COL32(0,0,0,128));
    const float width=std::min(std::max(1.f,2.f*scale),(b.x-a.x)*.25f);
    draw->AddRectFilled(a,{a.x+width,b.y},accent);
    draw->AddRectFilled({b.x-width,a.y},b,accent);
}
inline float BadgeInset(ImVec2 a, ImVec2 b) {
    return std::min((b.y-a.y)*.38f,(b.x-a.x)*.18f);
}
inline void TagSegmentBackground(ImDrawList* draw, ImVec2 a, ImVec2 b,
                                 float left, float right, ImU32 colour) {
    const float inset = BadgeInset(a,b);
    draw->PushClipRect({left,a.y},{right,b.y},true);
    draw->AddQuadFilled(a,{b.x,a.y},{b.x-inset,b.y},{a.x+inset,b.y},colour);
    draw->PopClipRect();
}
inline void BadgeEdges(ImDrawList* draw, ImVec2 a, ImVec2 b, float scale, ImU32 accent) {
    const float inset = BadgeInset(a,b);
    draw->AddLine(a,{a.x+inset,b.y},accent,1.5f*scale);
    draw->AddLine({b.x,a.y},{b.x-inset,b.y},accent,1.5f*scale);
}
// One weapon badge and one merged ammo/distance/kit strip, shared by preview and live ESP.
struct DetailBadgePart {
    const char* label;
    ImFont* font;
    float size;
};
inline ImVec2 MeasureDetailStrip(const DetailBadgePart* parts,int count,float scale) {
    if(count<=0) return {0.f,0.f};
    float width=16.f*scale,height=0.f;
    for(int i=0;i<count;++i) {
        const auto& p=parts[i];
        const ImVec2 extent=p.font->CalcTextSizeA(p.size,FLT_MAX,0.f,p.label);
        width+=extent.x;
        height=std::max(height,extent.y+4.f*scale);
    }
    return {width+(count-1)*8.f*scale,height};
}
inline ImVec2 DetailBadgesSize(const DetailBadgePart* parts,int count,float scale,bool hasWeapon) {
    if(count<=0) return {0.f,0.f};
    const int first=hasWeapon?1:0;
    const ImVec2 weapon=MeasureDetailStrip(parts,first,scale);
    const ImVec2 details=MeasureDetailStrip(parts+first,count-first,scale);
    return {weapon.x+details.x+(first && count>first?6.f*scale:0.f),
            std::max(weapon.y,details.y)};
}
inline void DrawDetailStrip(ImDrawList* draw,ImVec2 at,float width,float height,
                            const DetailBadgePart* parts,int count,float scale,ImU32 accent) {
    if(!draw || count<=0) return;
    WeaponBadge(draw,at,{at.x+width,at.y+height},scale,accent);
    float x=at.x+8.f*scale;
    for(int i=0;i<count;++i) {
        const auto& p=parts[i];
        const ImVec2 extent=p.font->CalcTextSizeA(p.size,FLT_MAX,0.f,p.label);
        OutlinedLabel(draw,p.font,p.size,p.label,x+extent.x*.5f,
                      at.y+(height-extent.y)*.5f,IM_COL32_WHITE,scale);
        x+=extent.x;
        if(i+1<count) {
            x+=4.f*scale;
            const float inset=std::min(3.f*scale,height*.25f);
            draw->AddLine({x,at.y+inset},{x,at.y+height-inset},accent,std::max(1.f,scale));
            x+=4.f*scale;
        }
    }
}
inline void DrawDetailBadges(ImDrawList* draw,ImVec2 at,const DetailBadgePart* parts,
                             int count,float scale,ImU32 accent,bool hasWeapon) {
    if(!draw || count<=0) return;
    const float height=DetailBadgesSize(parts,count,scale,hasWeapon).y;
    const int first=hasWeapon?1:0;
    if(first) {
        const float width=MeasureDetailStrip(parts,1,scale).x;
        DrawDetailStrip(draw,at,width,height,parts,1,scale,accent);
        at.x+=width+6.f*scale;
    }
    if(count>first) {
        const float width=MeasureDetailStrip(parts+first,count-first,scale).x;
        DrawDetailStrip(draw,at,width,height,parts+first,count-first,scale,accent);
    }
}
// Transparent, horizontally centred detail row. Caller fixes the order: weapon, distance, ammo.
inline float DetailRowWidth(const DetailBadgePart* parts,int count,float scale) {
    float w=0.f;
    for(int i=0;i<count;++i) {
        w+=parts[i].font->CalcTextSizeA(parts[i].size,FLT_MAX,0.f,parts[i].label).x;
        if(i+1<count) w+=parts[i].font->CalcTextSizeA(parts[i].size,FLT_MAX,0.f,"|").x+8.f*scale;
    }
    return w;
}
inline float PlayerDetailsHeight(const DetailBadgePart* parts,int count,float scale,bool kitIcon) {
    if(count<=0) return 0.f;
    float h=0.f;
    for(int i=0;i<count;++i) h=std::max(h,parts[i].font->CalcTextSizeA(parts[i].size,FLT_MAX,0.f,parts[i].label).y);
    if(kitIcon) h+=11.f*scale;
    return h;
}
// No plate, no border: outlined white text, accent separators, optional centred kit icon below.
inline void DrawPlayerDetails(ImDrawList* draw,float centreX,float top,const DetailBadgePart* parts,int count,
                              float scale,ImU32 accent,bool kitIcon) {
    if(!draw||count<=0) return;
    const float width=DetailRowWidth(parts,count,scale);
    float rowH=0.f;
    for(int i=0;i<count;++i) rowH=std::max(rowH,parts[i].font->CalcTextSizeA(parts[i].size,FLT_MAX,0.f,parts[i].label).y);
    const float padX=6.f*scale,padY=3.f*scale;
    const float plateH=rowH+(kitIcon?11.f*scale:0.f);
    draw->AddRectFilled({centreX-width*.5f-padX,top-padY},{centreX+width*.5f+padX,top+plateH+padY},IM_COL32(0,0,0,128),3.f*scale);
    float x=centreX-width*.5f;
    for(int i=0;i<count;++i) {
        const auto& p=parts[i];
        const ImVec2 e=p.font->CalcTextSizeA(p.size,FLT_MAX,0.f,p.label);
        OutlinedLabel(draw,p.font,p.size,p.label,x+e.x*.5f,top,IM_COL32_WHITE,scale);
        x+=e.x;
        if(i+1<count) {
            const ImVec2 s=p.font->CalcTextSizeA(p.size,FLT_MAX,0.f,"|");
            x+=4.f*scale;
            OutlinedLabel(draw,p.font,p.size,"|",x+s.x*.5f,top,accent,scale);
            x+=s.x+4.f*scale;
        }
    }
    if(!kitIcon) return;
    const float s=9.f*scale;
    const float cy=top+rowH+2.f*scale+s*.5f;
    const ImVec2 a(centreX-s*.5f,cy-s*.5f),b(centreX+s*.5f,cy+s*.5f);
    draw->AddRect(a,b,IM_COL32_WHITE,2.f*scale,0,1.5f*scale);
    draw->AddCircleFilled({centreX,cy},1.6f*scale,IM_COL32(0,0,0,190),8);
    draw->AddCircleFilled({centreX,cy},1.1f*scale,IM_COL32_WHITE,8);
}
// mode: 0 = Off, 1 = Text, 2 = Icons.
// World items use bare, centered text or glyphs; player badges are unchanged.
inline void WorldTag(ImDrawList* draw, ImFont* textFont, float textSize,
                     const char* text, float centreX, float top, ImU32 colour,
                     int mode, ImFont* iconFont, char glyph,
                     float scale, ImU32 /*accent*/) {
    if (!draw || !textFont || !text || mode==0) return;
    const float iconSize = 18.f*scale;
    const char symbol[2] = {glyph, 0};
    const bool fontIcon = mode==2 && glyph && iconFont &&
        iconFont->IsGlyphInFont(static_cast<ImWchar>(static_cast<unsigned char>(glyph)));
    ImFont* font = fontIcon ? iconFont : textFont;
    const float size = fontIcon ? iconSize : textSize;
    const char* label = fontIcon ? symbol : text;
    const float height = font->CalcTextSizeA(size,FLT_MAX,0.f,label).y;
    OutlinedLabel(draw,font,size,label,centreX,top-height-3.f*scale,colour,scale);
}

inline void PlayerName(ImDrawList* draw, ImFont* font, float size, const char* text,
                       float centreX, float y, ImU32 /*colour*/, ImU32 accent, float scale) {
    if (!draw || !font || !text || !*text)
        return;

    const ImVec2 measured = font->CalcTextSizeA(size, FLT_MAX, 0.f, text);
    const float padX = 8.f * scale;
    const float padY = 3.f * scale;
    const ImVec2 a(std::floor(centreX - measured.x * .5f - padX),
                   std::floor(y - padY));
    const ImVec2 b(a.x + measured.x + padX * 2.f,
                   a.y + measured.y + padY * 2.f);

    draw->AddRectFilled(a, b, IM_COL32(0, 0, 0, 128));
    const float barWidth = std::min(std::max(1.f, 2.f * scale), (b.x - a.x) * .2f);
    draw->AddRectFilled(a, {a.x + barWidth, b.y}, accent);
    draw->AddRectFilled({b.x - barWidth, a.y}, b, accent);
    OutlinedLabel(draw, font, size, text, centreX, a.y + padY, IM_COL32_WHITE, scale);
}


inline void HeadCircle(ImDrawList* draw, ImVec2 center, float height, ImU32 colour, float size, float scale=1.f) {
    const float radius=std::clamp(height*.045f,2.f*scale,18.f*scale)*size;
    draw->AddCircle(center,radius,IM_COL32(0,0,0,180),0,3.f*scale);
    draw->AddCircle(center,radius,colour,0,1.25f*scale);
}

inline void NameTag(ImDrawList* draw, ImFont* font, float size, const char* text,float centreX,
                    float top, ImU32 colour,float scale=1.f, ImU32 background=IM_COL32(18,18,21,218)) {
    const ImVec2 measured=font->CalcTextSizeA(size,FLT_MAX,0,text);
    const float width=measured.x+14*scale,height=size+7*scale;
    const ImVec2 at(std::floor(centreX-width*.5f),std::floor(top-height-7*scale));
    draw->AddRectFilled(at,ImVec2(at.x+width,at.y+height),background,4*scale);
    draw->AddLine({at.x+2*scale,at.y+4*scale},{at.x+2*scale,at.y+height-4*scale},IM_COL32(255,0,102,(colour>>IM_COL32_A_SHIFT)&255u),2*scale);
    OutlinedLabel(draw,font,size,text,centreX,at.y+3*scale,colour,scale);
}
}
