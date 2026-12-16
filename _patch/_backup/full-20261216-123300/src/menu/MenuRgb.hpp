#pragma once
#include "imgui.h"
#include <algorithm>
#include <cmath>

namespace arctic_theme {
// All accent samples use ImGui's elapsed time. Position adds a spatial phase.
inline ImVec4 Spectrum(ImVec2 at = {}) {
    const double phase = ImGui::GetTime() / 30.0 + at.x / 1200.0 + at.y / 2400.0;
    ImVec4 colour(0, 0, 0, 1);
    ImGui::ColorConvertHSVtoRGB(float(phase - std::floor(phase)), .86f, 1.f,
                               colour.x, colour.y, colour.z);
    return colour;
}

// Recolour only the vertices emitted by an explicitly accented primitive.
// Retaining alpha also retains its antialiased edges and disabled/hover fade.
inline void ShadeAccent(ImDrawList* draw, int first, float span = 1.f) {
    if (first >= draw->VtxBuffer.Size) return;
    const float origin = draw->VtxBuffer[first].pos.x;
    for (int i = first; i < draw->VtxBuffer.Size; ++i) {
        auto& v = draw->VtxBuffer[i];
        const ImVec4 original = ImGui::ColorConvertU32ToFloat4(v.col);
        const float level = std::max({original.x, original.y, original.z});
        auto c = Spectrum({origin + (v.pos.x-origin)*span, v.pos.y});
        v.col = ImGui::ColorConvertFloat4ToU32({c.x*level,c.y*level,c.z*level,original.w});
    }
}
inline void AccentLine(ImDrawList* draw, ImVec2 a, ImVec2 b, ImU32 ink, float thickness, bool rgb) {
    if (!draw || !std::isfinite(a.x) || !std::isfinite(b.x) ||
        !std::isfinite(a.y) || b.x<=a.x)return;
    // At the 75% menu scale a subpixel RGB quad can rasterize away. Use
    // a pixel-aligned strip with at least two physical pixels in both modes.
    const float pixelHeight=std::max(2.f,std::ceil(std::max(0.f,thickness)));
    const float y=std::floor(a.y)+.5f;
    const ImVec2 from(a.x,y-pixelHeight*.5f);
    const ImVec2 to(b.x,y+pixelHeight*.5f);
    if (!rgb || b.x-a.x < 16.f) {
        draw->AddRectFilled(from,to,ink);
        return;
    }
    const ImVec4 source=ImGui::ColorConvertU32ToFloat4(ink);
    const float level=std::max({source.x,source.y,source.z});
    auto sample=[&](float x) {
        auto c=Spectrum({x,y});
        return ImGui::ColorConvertFloat4ToU32({c.x*level,c.y*level,c.z*level,source.w});
    };
    constexpr int segments=24;
    float left=a.x;
    ImU32 previous=sample(left);
    for(int i=1;i<=segments;++i){
        const float right=a.x+(b.x-a.x)*float(i)/float(segments);
        const ImU32 next=sample(right);
        draw->AddRectFilledMultiColor({left,from.y},{right,to.y},
            previous,next,next,previous);
        left=right;previous=next;
    }
}
}
