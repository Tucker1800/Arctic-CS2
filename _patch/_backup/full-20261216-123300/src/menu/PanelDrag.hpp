#pragma once
#include "src/menu/Typography.hpp"
#include "imgui.h"
#include <algorithm>

namespace arctic_panels {
struct Rect { ImVec2 position, size; };

// State is kept separately for each tab. A sole occupied column fills the page.
class Pair {
    int columns_[2]{0, 1};
    int first_ = 0;
    int dragged_ = -1;
    bool cancelled_ = false;
public:
    Rect Bounds(int panel, ImVec2 at, ImVec2 size, float gap, float firstShare = .5f) const {
        if (columns_[0] == columns_[1]) {
            const float height = (size.y - gap) * .5f;
            if (panel != first_) at.y += height + gap;
            return {at, {size.x, height}};
        }
        const float width = (size.x - gap) * (panel == 0 ? firstShare : 1.f - firstShare);
        if (columns_[panel]) at.x += size.x - width;
        return {at, {width, size.y}};
    }

    void Handle(int panel, ImVec2 at, ImVec2 size) {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) cancelled_ = false;
        ImGui::PushID(panel);
        ImGui::SetCursorScreenPos(at);
        ImGui::InvisibleButton("##panelTitle", size);
        if (ImGui::IsItemHovered() || ImGui::IsItemActive())
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        if (!cancelled_ && ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) dragged_ = panel;
        ImGui::PopID();
    }

    void Heading(int panel, const char* title) {
        const auto at = ImGui::GetCursorScreenPos();
        Handle(panel, at, {std::max(1.f, ImGui::GetContentRegionAvail().x), ImGui::GetTextLineHeight()});
        arctic_ui::Text(ImGui::GetWindowDrawList(),at, ImGui::GetColorU32(ImGuiCol_Text), title);
        ImGui::Separator();
    }

    void Finish(ImVec2 at, ImVec2 size, float gap, ImU32 accent, bool allowStack = true) {
        if (dragged_ < 0) return;
        const auto mouse = ImGui::GetIO().MousePos;
        if (mouse.x >= at.x && mouse.x <= at.x + size.x &&
            mouse.y >= at.y && mouse.y <= at.y + size.y &&
            !ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            const int column = mouse.x < at.x + size.x * .5f ? 0 : 1;
            const int other = 1 - dragged_;
            const bool before = mouse.y < at.y + size.y * .5f;
            const float width = (size.x - gap) * .5f;
            const float x = at.x + column * (width + gap);
            const float y = at.y + (columns_[other] == column && !before ? size.y : 0.f);
            ImGui::GetWindowDrawList()->AddLine({x, y}, {x + width, y}, accent, 2.f);
            if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
                columns_[dragged_] = column;
                if (columns_[other] == column) {
                    if (allowStack) first_ = before ? dragged_ : other;
                    else columns_[other] = 1 - column;
                }
            }
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) || ImGui::IsKeyPressed(ImGuiKey_Escape)) Cancel();
    }

    void Cancel() {
        dragged_ = -1;
        cancelled_ = ImGui::GetCurrentContext() && ImGui::IsMouseDown(ImGuiMouseButton_Left);
    }
};
}
