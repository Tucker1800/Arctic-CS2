#pragma once
#include "imgui.h"
#include <algorithm>
#include <cmath>

// Uniform menu typography: pure white by default with a thin solid black ring
// on all sides that scales with the font size. The colour argument is passed
// through untouched so per-element custom selections survive.
namespace arctic_ui {
inline constexpr ImU32 kInk = IM_COL32(255, 255, 255, 255);

inline float OutlineWidth(float size) {
    return std::clamp(std::round(size / 11.f), 1.f, 3.f);
}

inline void Text(ImDrawList* draw, ImFont* font, float size, ImVec2 at, ImU32 colour, const char* text) {
    if (!draw || !font || !text || !*text) return;
    const unsigned alpha = (colour >> IM_COL32_A_SHIFT) & 255u;
    const ImU32 ring = IM_COL32(0, 0, 0, alpha);
    const float w = OutlineWidth(size);
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
            if (dx || dy)
                draw->AddText(font, size, ImVec2(at.x + dx * w, at.y + dy * w), ring, text);
    draw->AddText(font, size, at, colour, text);
}

inline void Text(ImDrawList* draw, ImVec2 at, ImU32 colour, const char* text) {
    Text(draw, ImGui::GetFont(), ImGui::GetFontSize(), at, colour, text);
}
}
