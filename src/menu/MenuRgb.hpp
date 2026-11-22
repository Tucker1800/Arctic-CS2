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
    if (!rgb || b.x-a.x < 16.f) { draw->AddLine(a,b,ink,thickness); return; }
    const ImVec4 source = ImGui::ColorConvertU32ToFloat4(ink);
    const float level = std::max({source.x, source.y, source.z});
    auto sample = [&](float x) {
        auto c = Spectrum({x,a.y});
        return ImGui::ColorConvertFloat4ToU32({c.x*level,c.y*level,c.z*level,source.w});
    };
    float left = a.x;
    ImU32 previous = sample(left);
    for (int i=1; i<=16; ++i) {
        const float right = a.x + (b.x-a.x)*i/16.f;
        const ImU32 next = sample(right);
        draw->AddRectFilledMultiColor({left,a.y-thickness*.5f},{right,a.y+thickness*.5f},
                                      previous,next,next,previous);
        left=right;previous=next;
    }
}
}
