#pragma once
#include "Watermark.h"
#include <algorithm>
namespace hud_placement {
inline int spectatorFrame = -1;
inline float spectatorLeft{}, spectatorRight{}, spectatorTop{}, spectatorBottom{};
inline void RecordSpectators(ImVec2 at, float width, float height) {
    spectatorFrame = ImGui::GetFrameCount();
    spectatorLeft = at.x;
    spectatorRight = at.x + width;
    spectatorTop = at.y;
    spectatorBottom = at.y + height;
}
inline ImVec2 SpeedPanelPosition(float width, float height) {
    const auto* viewport = ImGui::GetMainViewport();
    const float inset = base_ui::WatermarkInset;
    const ImVec2 origin(viewport->Pos.x + inset, viewport->Pos.y + inset);
    ImVec2 at(origin.x + std::max(0.f, viewport->Size.x - width - 2.f * inset), origin.y);
    if (spectatorFrame >= 0 && ImGui::GetFrameCount() - spectatorFrame <= 1 &&
        at.x < spectatorRight + 8.f && at.x + width + 8.f > spectatorLeft &&
        at.y < spectatorBottom && at.y + height > spectatorTop) {
        const float left = spectatorLeft - width - 8.f;
        if (left >= origin.x)
            at.x = left;
        else
            at.y = std::min(spectatorBottom + 8.f, origin.y + std::max(0.f, viewport->Size.y - height - 2.f * inset));
    }
    return at;
}
}
