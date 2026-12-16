#pragma once
#include "imgui.h"
#include "src/grenades/Lineups.hpp"
#include <cstddef>
#include <cstdio>

namespace lineups {
// Bit order matches the menu combo: smoke flash he molotov incendiary decoy.
inline unsigned g_typeMask = 0xFFFFFFFFu;
inline int g_highlight = -1;

inline int TypeBit(int grenade) {
    switch (grenade) {
        case 44: return 0;
        case 43: return 1;
        case 48: return 2;
        case 45: return 3;
        case 47: return 4;
        case 46: return 5;
    }
    return -1;
}

inline ImU32 TypeColour(int grenade, int alpha) {
    switch (grenade) {
        case 44: return IM_COL32(150, 205, 255, alpha);
        case 43: return IM_COL32(255, 236, 140, alpha);
        case 48: return IM_COL32(255, 152, 92, alpha);
        case 45: return IM_COL32(255, 118, 88, alpha);
        case 47: return IM_COL32(255, 100, 70, alpha);
        case 46: return IM_COL32(172, 192, 172, alpha);
    }
    return IM_COL32(150, 205, 255, alpha);
}

inline const char* TypeTag(int grenade) {
    switch (grenade) {
        case 44: return "smoke";
        case 43: return "flash";
        case 48: return "he";
        case 45: return "molotov";
        case 47: return "incend";
        case 46: return "decoy";
    }
    return "nade";
}

// Call once per frame from the ESP pass. `highlight` is the index Match() just
// returned, or -1. `typeMask` bit i enables kGrenadeIds[i] from the menu.
template <class Project>
void Draw(ImDrawList* draw, float eyeX, float eyeY, float eyeZ, Project project,
          unsigned typeMask = 0xFFFFFFFFu, int highlight = -1) {
    const auto& all = All();
    const std::string& map = CurrentMap();
    for (std::size_t idx = 0; idx < all.size(); ++idx) {
        const auto& e = all[idx];
        const int bit = TypeBit(e.grenade);
        if (bit >= 0 && !(typeMask & (1u << bit))) continue;
        if (!map.empty() && e.map != map) continue;

        float sx = 0, sy = 0;
        if (!project(e.position.x, e.position.y, e.position.z, sx, sy)) continue;
        const float dx = e.position.x - eyeX, dy = e.position.y - eyeY;
        const float distance = dx*dx + dy*dy;
        if (distance > 1200.f * 1200.f) continue;

        const bool here = int(idx) == highlight;
        const ImU32 colour = TypeColour(e.grenade, here ? 255 : 190);
        const float radius = here ? 22.f : 17.f;

        draw->AddCircle({sx, sy}, radius, colour, 0, here ? 3.f : 2.f);
        draw->AddCircleFilled({sx, sy}, here ? 4.f : 2.5f, colour);

        char label[80];
        std::snprintf(label, sizeof(label), "%.0fm  %s%s", distance * 0.0254f,
                      e.name.empty() ? TypeTag(e.grenade) : e.name.c_str(),
                      here ? "  < here" : "");
        const ImVec2 size = ImGui::CalcTextSize(label);
        draw->AddText({sx - size.x * .5f, sy - radius - 3.f}, colour, label);
    }
}
} // namespace lineups
