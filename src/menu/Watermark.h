#pragma once
#include "MenuTheme.hpp"
#include <cstdio>

namespace base_ui {
inline constexpr float WatermarkInset = 18.f;

inline void DrawWatermarkPanel(ImDrawList* draw, ImVec2 topLeft, float width, float height) {
    const ImVec2 bottomRight(topLeft.x + width, topLeft.y + height);
    draw->AddRectFilled(ImVec2(topLeft.x + 2.f, topLeft.y + 4.f),
                        ImVec2(bottomRight.x + 2.f, bottomRight.y + 4.f),
                        IM_COL32(0, 0, 0, 65), 8.f);
    draw->AddRectFilled(topLeft, bottomRight, ImGui::ColorConvertFloat4ToU32(arctic_theme::Translucent(arctic_theme::Surface(), .97f)), 8.f);
    draw->AddRect(topLeft, bottomRight, ImGui::ColorConvertFloat4ToU32(arctic_theme::Border()), 8.f);
    draw->AddRectFilled(ImVec2(topLeft.x + 9.f, topLeft.y + 10.f),
                        ImVec2(topLeft.x + 12.f, bottomRight.y - 10.f),
                        ImGui::ColorConvertFloat4ToU32(arctic_theme::Accent()), 1.5f);
}

// Screen-space branding, independent of menu visibility and game state.
inline void RenderWatermark(bool showFps) {
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    char fpsText[64]{};
    const char* text = "Arctic Internal";
    if(showFps) {
        std::snprintf(fpsText,sizeof(fpsText),"Arctic Internal  |  %.0f FPS",ImGui::GetIO().Framerate);
        text=fpsText;
    }
    const ImVec2 textSize = ImGui::CalcTextSize(text);
    const float width = textSize.x + 38.f;
    const float height = textSize.y + 22.f;
    const ImVec2 topLeft(viewport->Pos.x + WatermarkInset,
                        viewport->Pos.y + WatermarkInset);
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    DrawWatermarkPanel(draw, topLeft, width, height);
    draw->AddText(ImVec2(topLeft.x + 23.f, topLeft.y + 11.f),
                  ImGui::ColorConvertFloat4ToU32(arctic_theme::Text()), text);
}
}