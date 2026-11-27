#pragma once
#include "MenuTheme.hpp"
#include <cstdio>
#include <ctime>

namespace base_ui {
inline constexpr float WatermarkInset = 18.f;

inline void DrawWatermarkPanel(ImDrawList* draw, ImVec2 topLeft, float width, float height, ImVec4 accent = arctic_theme::Accent()) {
    const ImVec2 bottomRight(topLeft.x + width, topLeft.y + height);
    draw->AddRectFilled(ImVec2(topLeft.x + 2.f, topLeft.y + 4.f),
                        ImVec2(bottomRight.x + 2.f, bottomRight.y + 4.f),
                        IM_COL32(0, 0, 0, 65), appearance::Round(8.f));
    draw->AddRectFilled(topLeft, bottomRight, ImGui::ColorConvertFloat4ToU32(arctic_theme::Translucent(arctic_theme::Surface(), .97f)), appearance::Round(8.f));
    draw->AddRect(topLeft, bottomRight, ImGui::ColorConvertFloat4ToU32(arctic_theme::Border()), appearance::Round(8.f));
    draw->AddRectFilled(ImVec2(topLeft.x + 9.f, topLeft.y + 10.f),
                        ImVec2(topLeft.x + 12.f, bottomRight.y - 10.f),
                        ImGui::ColorConvertFloat4ToU32(accent), appearance::Round(1.5f));
}

// Screen-space branding, independent of menu visibility and game state.
inline void RenderWatermark(bool showFps, ImVec4 accent = arctic_theme::Accent(), bool rgb = arctic_theme::rgbEnabled, bool showClock = false) {
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    char label[96]{};
    const char* text = "Arctic Internal";
    static std::time_t lastClockSecond = 0;
    static char clockLabel[8]{};
    if (showClock) {
        const std::time_t now = std::time(nullptr);
        if (now != lastClockSecond) {
            std::tm local{};
#ifdef _WIN32
            localtime_s(&local, &now);
#else
            localtime_r(&now, &local);
#endif
            std::snprintf(clockLabel, sizeof(clockLabel), "%02d:%02d", local.tm_hour, local.tm_min);
            lastClockSecond = now;
        }
    }
    if (showFps || showClock) {
        if (showFps && showClock)
            std::snprintf(label, sizeof(label), "%s  %.0f FPS  %s", text, ImGui::GetIO().Framerate, clockLabel);
        else if (showFps)
            std::snprintf(label, sizeof(label), "%s  %.0f FPS", text, ImGui::GetIO().Framerate);
        else
            std::snprintf(label, sizeof(label), "%s  %s", text, clockLabel);
        text = label;
    }
    const ImVec2 textSize = ImGui::CalcTextSize(text);
    const float width = textSize.x + 38.f;
    const float height = textSize.y + 22.f;
    const ImVec2 topLeft(viewport->Pos.x + WatermarkInset,
                        viewport->Pos.y + WatermarkInset);
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    DrawWatermarkPanel(draw, topLeft, width, height, rgb ? arctic_theme::Spectrum(topLeft) : accent);
    const ImVec2 pen(topLeft.x + 23.f, topLeft.y + 11.f);
    const ImU32 white = ImGui::ColorConvertFloat4ToU32(arctic_theme::Text());
    draw->AddText(pen, white, text);
}
}
