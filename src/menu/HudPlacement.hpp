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
inline bool Place(const char* id, float width, float height, float& positionX, float& positionY, bool editable, bool autoSpeed, ImVec2& result) {
        const auto* viewport = ImGui::GetMainViewport();
        const auto size = viewport->Size;
        const float inset = base_ui::WatermarkInset;
        const float travelX = std::max(0.f, size.x - width - 2.f * inset);
        const float travelY = std::max(0.f, size.y - height - 2.f * inset);
        const float x = std::clamp(positionX, 0.f, 1.f);
        positionY = std::clamp(positionY, 0.f, 1.f);
        ImVec2 at(viewport->Pos.x + inset + travelX * x,
                  viewport->Pos.y + inset + travelY * positionY);
        if (autoSpeed && spectatorFrame >= 0 && ImGui::GetFrameCount() - spectatorFrame <= 1 &&
            at.x < spectatorRight + 8.f && at.x + width + 8.f > spectatorLeft &&
            at.y < spectatorBottom && at.y + height > spectatorTop) {
            const float left = spectatorLeft - width - 8.f;
            if (left >= viewport->Pos.x + inset)
                at.x = left;
            else
                at.y = std::min(spectatorBottom + 8.f, viewport->Pos.y + inset + travelY);
        }
        bool moved = false;
        if (editable) {
            ImGui::SetNextWindowPos(at, ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(width, height), ImGuiCond_Always);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
            const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration |
                ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing;
            if (ImGui::Begin(id, nullptr, flags)) {
                ImGui::SetCursorScreenPos(at);
                ImGui::InvisibleButton("##drag", ImVec2(width, height));
                if (ImGui::IsItemHovered() || ImGui::IsItemActive())
                    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
                if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                    const ImVec2 delta = ImGui::GetIO().MouseDelta;
                    if (travelX > 0.f) positionX = std::clamp((at.x - viewport->Pos.x - inset + delta.x) / travelX, 0.f, 1.f);
                    if (travelY > 0.f) positionY = std::clamp((at.y - viewport->Pos.y - inset + delta.y) / travelY, 0.f, 1.f);
                    moved = delta.x != 0.f || delta.y != 0.f;
                }
            }
            ImGui::End();
            ImGui::PopStyleVar();
            if (moved) at = ImVec2(viewport->Pos.x + inset + travelX * positionX,
                        viewport->Pos.y + inset + travelY * positionY);
        }
        result = at;
        return moved;
}
}
