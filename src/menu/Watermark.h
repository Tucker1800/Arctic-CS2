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
#if defined(ARCTIC_BETA) && ARCTIC_BETA
    constexpr char betaName[] = "Arctic Internal";
    constexpr char betaBadge[] = "BETA";
    const char* stats = text + sizeof(betaName) - 1;
    const ImVec2 nameSize = ImGui::CalcTextSize(betaName);
    const ImVec2 badgeSize = ImGui::CalcTextSize(betaBadge);
    const float badgeWidth = badgeSize.x + 12.f;
    const float badgeHeight = badgeSize.y + 4.f;
    const float badgeGap = 8.f;
    const float width = nameSize.x + badgeGap + badgeWidth + ImGui::CalcTextSize(stats).x + 38.f;
#else
    const float width = textSize.x + 38.f;
#endif
    const float height = textSize.y + 22.f;
    const ImVec2 topLeft(viewport->Pos.x + WatermarkInset,
                        viewport->Pos.y + WatermarkInset);
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    DrawWatermarkPanel(draw, topLeft, width, height, rgb ? arctic_theme::Spectrum(topLeft) : accent);
    const ImVec2 pen(topLeft.x + 23.f, topLeft.y + 11.f);
    const ImU32 white = ImGui::ColorConvertFloat4ToU32(arctic_theme::Text());
#if defined(ARCTIC_BETA) && ARCTIC_BETA
    draw->AddText(pen, white, betaName);
    const ImVec2 badgeMin(pen.x + nameSize.x + badgeGap, topLeft.y + (height - badgeHeight) * .5f);
    const ImVec2 badgeMax(badgeMin.x + badgeWidth, badgeMin.y + badgeHeight);
    const ImVec4 badgeColour = arctic_theme::Translucent(ImVec4(1.f, 0.f, .4f, 1.f), .97f);
    draw->AddRectFilled(badgeMin, badgeMax, ImGui::ColorConvertFloat4ToU32(badgeColour), appearance::Round(3.f));
    draw->AddText(ImVec2(badgeMin.x + 6.f, badgeMin.y + 2.f), IM_COL32_WHITE, betaBadge);
    if (*stats)
        draw->AddText(ImVec2(badgeMax.x, pen.y), white, stats);
#else
    draw->AddText(pen, white, text);
#endif
}
}
