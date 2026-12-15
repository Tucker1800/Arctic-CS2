#pragma once
#include "src/menu/EspLayout.hpp"
#include "EspVisualStyle.hpp"
#include <cstdio>

// Adapted from NOSENSE's MIT-licensed player_esp.cpp drawing options.
// Copyright (c) 2026 NOSENSE contributors. See Licenses/NOSENSE-MIT.txt.
namespace visual_enhancements {
inline bool RectValid(ImVec2 a, ImVec2 b) {
    return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(b.x) && std::isfinite(b.y) && b.x > a.x &&
           b.y > a.y && std::abs(a.x) < 1.e6f && std::abs(a.y) < 1.e6f && std::abs(b.x) < 1.e6f &&
           std::abs(b.y) < 1.e6f;
}
inline ImU32 Shade(ImU32 color, float factor) {
    auto c = ImGui::ColorConvertU32ToFloat4(color);
    c.x *= factor;
    c.y *= factor;
    c.z *= factor;
    return ImGui::ColorConvertFloat4ToU32(c);
}
inline void Box(ImDrawList* draw, ImVec2 a, ImVec2 b, ImU32 color, int style, float scale = 1.f, ImU32 fill = 0,
                float stroke = 1.f) {
    if (!draw || !RectValid(a, b) || !std::isfinite(scale) || scale <= 0 || !std::isfinite(stroke) || stroke <= 0)
        return;
    const float line = std::clamp(stroke, .5f, 4.f) * scale;
    const float radius = style == 2 ? std::min({6.f * scale, (b.x - a.x) * .2f, (b.y - a.y) * .2f}) : 0.f;
    if (fill & IM_COL32_A_MASK)
        draw->AddRectFilled(a, b, fill, radius);
    const ImU32 outline = IM_COL32(0, 0, 0, 220);
    if (style == 2) {
        // One thin black stroke on either side of the selected colour.
        const float thin = scale;
        const float offset = (line + thin) * .5f;
        draw->AddRect({a.x-offset,a.y-offset}, {b.x+offset,b.y+offset},
                      outline, radius+offset, 0, thin);
        draw->AddRect(a, b, color, radius, 0, line);
        const ImVec2 innerMin(a.x+offset,a.y+offset), innerMax(b.x-offset,b.y-offset);
        if (RectValid(innerMin, innerMax))
            draw->AddRect(innerMin, innerMax, outline, std::max(0.f,radius-offset), 0, thin);
        return;
    }
    if (style == 0) {
        const float edge = std::min((b.x - a.x) * .14f, (b.y - a.y) * .06f);
        ImVec4 shade = ImGui::ColorConvertU32ToFloat4(color);
        shade.x *= .85f;
        shade.y *= .85f;
        shade.z *= .85f;
        const ImU32 cornerColor = ImGui::ColorConvertFloat4ToU32(shade);
        // Outer and inner black rings like the rounded style. A single centred
        // stroke is half hidden behind the colour line at these widths.
        const float thin = scale;
        const float offset = (line + thin) * .5f;
        draw->AddRect({a.x - offset, a.y - offset}, {b.x + offset, b.y + offset}, outline, 0.f, 0, thin);
        draw->AddRect(a, b, color, 0.f, 0, line);
        const ImVec2 innerMin(a.x + offset, a.y + offset), innerMax(b.x - offset, b.y - offset);
        if (RectValid(innerMin, innerMax))
            draw->AddRect(innerMin, innerMax, outline, 0.f, 0, thin);
        for (int ix = 0; ix < 2; ++ix)
            for (int iy = 0; iy < 2; ++iy) {
                const ImVec2 corner(ix ? b.x : a.x, iy ? b.y : a.y);
                const ImVec2 points[] = {{corner.x + (ix ? -edge : edge), corner.y},
                                         corner,
                                         {corner.x, corner.y + (iy ? -edge : edge)}};
                draw->AddPolyline(points, 3, cornerColor, line * 1.6f);
            }
        return;
    }
    const float length = std::min(b.x - a.x, b.y - a.y) * .18f;
    // Outline all corners before drawing colour so neighbouring strokes cannot
    // cover the coloured line on small boxes. A 3px backing around a 1px line
    // leaves a thin black border on both sides, matching the 3D box edges.
    for (int pass = 0; pass < 2; ++pass)
        for (int ix = 0; ix < 2; ++ix)
            for (int iy = 0; iy < 2; ++iy) {
                const ImVec2 corner(ix ? b.x : a.x, iy ? b.y : a.y);
                const ImVec2 points[] = {{corner.x + (ix ? -length : length), corner.y},
                                         corner,
                                         {corner.x, corner.y + (iy ? -length : length)}};
                draw->AddPolyline(points, 3, pass == 0 ? outline : color, pass == 0 ? line + 2.f * scale : line);
            }
}
inline void Bar(ImDrawList* draw, ImVec2 a, ImVec2 b, float ratio, bool vertical, ImU32 color, int style,
                float scale = 1.f) {
    if (!draw || !RectValid(a, b) || !std::isfinite(ratio) || !std::isfinite(scale) || scale <= 0)
        return;
    ratio = std::clamp(ratio, 0.f, 1.f);
    draw->AddRectFilled({a.x - scale, a.y - scale}, {b.x + scale, b.y + scale}, IM_COL32(18, 18, 21, 210), scale);
    draw->AddRectFilled(a, b, IM_COL32(34, 34, 38, 170));
    if (ratio <= 0)
        return;
    const float length = vertical ? b.y - a.y : b.x - a.x;
    if (style == 2) {
        const int cells = int(std::clamp(length / (4.f * scale), 1.f, 10.f));
        const float step = length / cells, gap = cells > 1 ? std::min(scale, step * .2f) : 0.f;
        for (int i = 0; i < cells; ++i) {
            const float fill = std::clamp(ratio * cells - i, 0.f, 1.f);
            if (fill <= 0)
                break;
            const float start = i * step, end = start + (step - gap) * fill;
            if (vertical)
                draw->AddRectFilled({a.x, b.y - end}, {b.x, b.y - start}, color);
            else
                draw->AddRectFilled({a.x + start, a.y}, {a.x + end, b.y}, color);
        }
    } else {
        ImVec2 start = a, end = b;
        if (vertical)
            start.y = b.y - length * ratio;
        else
            end.x = a.x + length * ratio;
        if (style == 1) {
            const ImU32 dim = Shade(color, .4f);
            draw->AddRectFilledMultiColor(start, end, vertical ? color : dim, color, vertical ? dim : color, dim);
        } else
            draw->AddRectFilled(start, end, color);
    }
}
inline void Health(ImDrawList* draw, ImVec2 a, ImVec2 b, int health, ImU32 color, int style, bool number,
                   float scale = 1.f) {
    if (!draw || !RectValid(a, b) || !std::isfinite(scale) || scale <= 0)
        return;
    Bar(draw, {a.x - 7 * scale, a.y}, {a.x - 4 * scale, b.y}, health / 100.f, true, color, style, scale);
    if (number) {
        char text[12];
        std::snprintf(text, sizeof(text), "%d", std::clamp(health, 0, 100));
        auto* font = ImGui::GetFont();
        const float size = 10 * scale;
        const float width = font->CalcTextSizeA(size, FLT_MAX, 0, text).x;
        const float y =
            std::clamp(b.y - (b.y - a.y) * std::clamp(health / 100.f, 0.f, 1.f), a.y, std::max(a.y, b.y - size));
        esp_style::OutlinedLabel(draw, font, size, text, a.x - 11 * scale - width * .5f, y, color, scale);
    }
}
inline void Armor(ImDrawList* draw, ImVec2 a, ImVec2 b, int armor, ImU32 color, int style, bool number,
                  float scale = 1.f) {
    if (!draw || !RectValid(a, b) || !std::isfinite(scale) || scale <= 0)
        return;
    Bar(draw, {a.x, b.y + 3 * scale}, {b.x, b.y + 6 * scale}, armor / 100.f, false, color, style, scale);
    if (number) {
        char text[12];
        std::snprintf(text, sizeof(text), "%d", std::clamp(armor, 0, 100));
        auto* font = ImGui::GetFont();
        const float size = 10 * scale, width = font->CalcTextSizeA(size, FLT_MAX, 0, text).x;
        esp_style::OutlinedLabel(draw, font, size, text, b.x + 5 * scale + width * .5f, b.y, color, scale);
    }
}
// Draw both the filled bar and its number from the same animated value.
// The label tracks the leading edge of the fill for every snapped orientation:
// bottom-to-top for vertical bars, left-to-right for horizontal bars.
// The neutral tail is separate from the two independently animated value bars.
inline void DrawConceptTracks(ImDrawList* draw, const esp_layout::Bars& bars) {
    if (!draw) return;
    for (const auto& track : bars.conceptTracks)
        if (RectValid(track.min, track.max))
            draw->AddRectFilled(track.min, track.max, IM_COL32(145, 145, 150, 145));
}
inline void LayoutBar(ImDrawList* draw, esp_layout::Rect rect, esp_layout::Edge edge, float value, ImU32 colour,
                      int style, bool number, float scale, bool health = true, bool previewOutline = false) {
    if (!draw || !RectValid(rect.min, rect.max) || !std::isfinite(value) || !std::isfinite(scale) || scale <= 0.f)
        return;
    const float fraction = std::clamp(value / 100.f, 0.f, 1.f);
    if (style == 3) {
        const ImVec2 a = rect.min, b = rect.max;
        const bool side = esp_layout::Vertical(edge);
        const bool right = edge == esp_layout::Right;
        const ImU32 white = IM_COL32(245,245,245,255);
        const float x = a.x + (side && right ? 12.f : 5.5f) * scale;
        const float y = side ? a.y + 7.f * scale : a.y + 5.f * scale;
        const float u = scale;
        const float stroke = std::max(1.f, .85f * u);
        if (health) {
            const ImVec2 cross[] = {
                {x-1.2f*u,y-4.f*u},{x+1.2f*u,y-4.f*u},{x+1.2f*u,y-1.2f*u},
                {x+4.f*u,y-1.2f*u},{x+4.f*u,y+1.2f*u},{x+1.2f*u,y+1.2f*u},
                {x+1.2f*u,y+4.f*u},{x-1.2f*u,y+4.f*u},{x-1.2f*u,y+1.2f*u},
                {x-4.f*u,y+1.2f*u},{x-4.f*u,y-1.2f*u},{x-1.2f*u,y-1.2f*u}
            };
            for (int k=0;k<12;++k) draw->AddLine(cross[k],cross[(k+1)%12],IM_COL32(0,0,0,170),stroke+2.f*std::max(1.f,std::round(scale)));
            for (int k=0;k<12;++k) draw->AddLine(cross[k],cross[(k+1)%12],white,stroke);
        } else {
            const ImVec2 shield[] = {{x-3.8f*u,y-3.f*u},{x,y-4.f*u},{x+3.8f*u,y-3.f*u},
                {x+3.2f*u,y+1.5f*u},{x,y+4.5f*u},{x-3.2f*u,y+1.5f*u}};
            for (int k=0;k<6;++k) draw->AddLine(shield[k],shield[(k+1)%6],IM_COL32(0,0,0,170),stroke+2.f*std::max(1.f,std::round(scale)));
            for (int k=0;k<6;++k) draw->AddLine(shield[k],shield[(k+1)%6],white,stroke);
        }
        // Left/right placements use true vertical fills; top/bottom are
        // retained as an explicit alternate snapped placement.
        if (side) {
            const float trackX = right ? a.x : b.x - 4.f*u;
            const ImVec2 start(trackX,a.y), end(trackX+4.f*u,b.y);
            draw->AddRectFilled(start,end,IM_COL32(34,34,38,210),u);
            if (fraction > 0.f)
                draw->AddRectFilled({start.x,end.y-(end.y-start.y)*fraction},end,colour,u);
        } else {
            const ImVec2 start(a.x,b.y-2.f*u);
            draw->AddRectFilled(start,b,IM_COL32(34,34,38,210),u);
            if (fraction > 0.f)
                draw->AddRectFilled(start,{a.x+(b.x-a.x)*fraction,b.y},colour,u);
        }
        if (number) {
            char label[8];
            std::snprintf(label,sizeof(label),"%d",int(std::lround(fraction*100.f)));
            const float size = 10.f*u;
            ImFont* font = esp_style::LabelFont(true);
            const float labelHeight = font->CalcTextSizeA(size,FLT_MAX,0.f,label).y;
            esp_style::OutlinedLabel(draw,font,size,label,
                a.x+(side && right ? 27.f : 21.f)*u,y-labelHeight*.5f,white,u,previewOutline);
        }
        return;
    }
    const bool vertical = esp_layout::Vertical(edge);
    Bar(draw, rect.min, rect.max, fraction, vertical, colour, style, scale);
    if (!number)
        return;

    char text[12];
    std::snprintf(text, sizeof(text), "%d", std::clamp(int(std::lround(value)), 0, 100));
    ImFont* font = esp_style::LabelFont();
    const float size = 10.f * scale;
    const ImVec2 measured = font->CalcTextSizeA(size, FLT_MAX, 0, text);
    const float x = vertical ? (edge == esp_layout::Left ? rect.min.x - measured.x * .5f - 4.f * scale
                                                         : rect.max.x + measured.x * .5f + 4.f * scale)
                             : rect.min.x + (rect.max.x - rect.min.x) * fraction;
    const float y =
        vertical ? std::clamp(rect.max.y - (rect.max.y - rect.min.y) * fraction - measured.y * .5f,
                              rect.min.y - measured.y * .5f, rect.max.y - measured.y * .5f)
                 : (edge == esp_layout::Bottom ? rect.max.y + 3.f * scale : rect.min.y - measured.y - 3.f * scale);
    esp_style::OutlinedLabel(draw, font, size, text, x, y, colour, scale, previewOutline);
}

inline void Line(ImDrawList* draw, ImVec2 a, ImVec2 b, ImU32 color, int style, float thickness = 1.5f,
                 float scale = 1.f) {
    if (!draw || !std::isfinite(a.x) || !std::isfinite(a.y) || !std::isfinite(b.x) || !std::isfinite(b.y) ||
        !std::isfinite(scale) || scale <= 0)
        return;
    if (style == 0) {
        draw->AddLine(a, b, color, thickness * scale);
        return;
    }
    const float dx = b.x - a.x, dy = b.y - a.y, length = std::hypot(dx, dy);
    if (!std::isfinite(length) || length < .01f)
        return;
    const float step = std::max(10.f * scale, length / 4096.f), dash = step * .6f;
    for (float start = 0; start < length; start += step) {
        const float end = std::min(start + dash, length);
        draw->AddLine({a.x + dx * start / length, a.y + dy * start / length},
                      {a.x + dx * end / length, a.y + dy * end / length}, color, thickness * scale);
    }
}
} // namespace visual_enhancements
