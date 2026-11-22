#pragma once
#include "imgui_internal.h"
#include <algorithm>
#include <cmath>

namespace arctic_theme {
// Apply after drawing the menu. Children share the root's coordinate system
// so the colour wave stays continuous across panels and while scrolling.
inline void TintWindow(ImGuiWindow* window, float origin, float inverseWidth,
                       const ImVec4 (&palette)[256]) {
    ImDrawList& list = *window->DrawList;
    for (const ImDrawCmd& cmd : list.CmdBuffer) {
        // User textures (catalogue art and portraits) retain their own colours.
        if (!cmd.TexRef._TexData || !cmd.ElemCount || cmd.UserCallback) continue;
        // An index may occur in several triangles. Set colour from its original
        // peak channel, which the tint preserves even on repeated visits.
        for (unsigned i = 0; i < cmd.ElemCount; ++i) {
            auto& v = list.VtxBuffer[cmd.VtxOffset + list.IdxBuffer[cmd.IdxOffset + i]];
            const int peak = std::max({int((v.col >> IM_COL32_R_SHIFT) & 255),
                int((v.col >> IM_COL32_G_SHIFT) & 255), int((v.col >> IM_COL32_B_SHIFT) & 255)});
            if (peak < 50) continue; // Keep the charcoal panels and black shadows.
            const float position = std::clamp((v.pos.x - origin) * inverseWidth, 0.f, 1.f);
            const auto& colour = palette[int(position * 255.f)];
            v.col = IM_COL32(int(peak * colour.x + .5f), int(peak * colour.y + .5f),
                             int(peak * colour.z + .5f), v.col >> IM_COL32_A_SHIFT);
        }
    }
    for (auto* child : window->DC.ChildWindows)
        if (child->Active && child->DrawList != window->DrawList)
            TintWindow(child, origin, inverseWidth, palette);
}

inline void ApplyMenuRgb(bool enabled) {
    if (!enabled) return;
    auto* root = ImGui::GetCurrentWindow();
    if (root->SkipItems || root->Size.x <= 0.f) return;
    ImVec4 palette[256];
    const float phase = float(std::fmod(ImGui::GetTime(), 30.0) / 30.0);
    for (int i = 0; i < 256; ++i) {
        auto& c = palette[i];
        ImGui::ColorConvertHSVtoRGB(std::fmod(phase + .55f * i / 255.f, 1.f),
                                   .48f, 1.f, c.x, c.y, c.z);
    }
    TintWindow(root, root->Pos.x, 1.f / root->Size.x, palette);
}
}
