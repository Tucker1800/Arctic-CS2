#pragma once
// Shared placement for the two screen-space HUD panels. Each keeps its own
// position; until a panel is dragged it is laid out from the right edge with the
// speed panel to the left of the spectator panel. Right-click resets a panel.
#include "imgui.h"
#include <algorithm>

namespace hud_layout {
enum Which { Spectator = 0, Speed = 1 };

inline float saved[2][2] = {{-1.f, -1.f}, {-1.f, -1.f}};
inline int captured = -1;
inline constexpr float Inset = 18.f;
inline constexpr float Gap = 8.f;

inline bool Moved(Which w) { return saved[w][0] >= 0.f && saved[w][1] >= 0.f; }
inline void Reset(Which w) { saved[w][0] = saved[w][1] = -1.f; }

inline ImVec2 Place(Which w, ImVec2 size, ImVec2 otherSize, bool otherOn) {
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    if (Moved(w)) return ImVec2(saved[w][0], saved[w][1]);
    const float rightX = disp.x - Inset;
    if (w == Spectator) return ImVec2(rightX - size.x, Inset);

    // Speed stacks under the spectator panel and follows it as rows arrive.
    float x, y;
    if (otherOn) { x = rightX - otherSize.x; y = Inset + otherSize.y + Gap; }
    else { x = rightX - size.x; y = Inset; }
    y = std::min(y, std::max(Inset, disp.y - Inset - size.y));
    return ImVec2(x, y);
}

inline void Drag(Which w, ImVec2 min, ImVec2 max) {
    const ImGuiIO& io = ImGui::GetIO();
    const bool over = io.MousePos.x >= min.x && io.MousePos.x <= max.x &&
                      io.MousePos.y >= min.y && io.MousePos.y <= max.y;
    if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
        saved[w][0] = saved[w][1] = -1.f;
        return;
    }
    if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) captured = w;
    if (captured != w) return;
    if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        const ImVec2 disp = ImGui::GetIO().DisplaySize;
        const float bx = Moved(w) ? saved[w][0] : min.x;
        const float by = Moved(w) ? saved[w][1] : min.y;
        saved[w][0] = std::clamp(bx + io.MouseDelta.x, 0.f, std::max(0.f, disp.x - (max.x - min.x)));
        saved[w][1] = std::clamp(by + io.MouseDelta.y, 0.f, std::max(0.f, disp.y - (max.y - min.y)));
    } else {
        captured = -1;
    }
}
}
