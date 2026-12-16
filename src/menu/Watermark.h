#pragma once
#include "MenuTheme.hpp"
#include "MenuFonts.hpp"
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
    constexpr char name[] = "ARCTIC INTERNAL";
    char stats[64]{};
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
    if (showFps && showClock)
        std::snprintf(stats, sizeof(stats), "%.0f FPS  %s", ImGui::GetIO().Framerate, clockLabel);
    else if (showClock)
        std::snprintf(stats, sizeof(stats), "%s", clockLabel);
    else if (showFps)
        std::snprintf(stats, sizeof(stats), "%.0f FPS", ImGui::GetIO().Framerate);

    const auto& faces = menu_fonts::faces;
    auto* label = menu_fonts::Or(faces.label, ImGui::GetFont());
    auto* brand = menu_fonts::Or(faces.brand, menu_fonts::Or(faces.heading, label));
    const float size = ImGui::GetFontSize();
    const float nameWidth = brand->CalcTextSizeA(size, 10000.f, 0.f, name).x;
    constexpr float gap = 8.f;
    float statsOffset = nameWidth;
#if defined(ARCTIC_BETA) && ARCTIC_BETA
    constexpr char badge[] = "BETA";
    auto* badgeFont = menu_fonts::Or(faces.heading, brand);
    const float badgeWidth = badgeFont->CalcTextSizeA(size, 10000.f, 0.f, badge).x + 12.f;
    statsOffset += gap + badgeWidth;
#endif
    const float statsWidth = *stats ? gap + label->CalcTextSizeA(size, 10000.f, 0.f, stats).x : 0.f;
    const float width = statsOffset + statsWidth + 38.f;
    const float height = size + 22.f;
    const ImVec2 topLeft(viewport->Pos.x + WatermarkInset,
                        viewport->Pos.y + WatermarkInset);
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    DrawWatermarkPanel(draw, topLeft, width, height, rgb ? arctic_theme::Spectrum(topLeft) : accent);
    const ImVec2 pen(topLeft.x + 23.f, topLeft.y + 11.f);
    const ImU32 white = ImGui::ColorConvertFloat4ToU32(arctic_theme::Text());
    draw->AddText(brand, size, pen, white, name);
#if defined(ARCTIC_BETA) && ARCTIC_BETA
    const ImVec2 badgeMin(pen.x + nameWidth + gap, pen.y - 2.f);
    const ImVec2 badgeMax(badgeMin.x + badgeWidth, badgeMin.y + size + 4.f);
    const ImVec4 badgeColour = arctic_theme::Translucent(ImVec4(1.f, 0.f, .4f, 1.f), .97f);
    draw->AddRectFilled(badgeMin, badgeMax, ImGui::ColorConvertFloat4ToU32(badgeColour), appearance::Round(3.f));
    draw->AddText(badgeFont, size, {badgeMin.x + 6.f, pen.y}, IM_COL32_WHITE, badge);
#endif
    if (*stats)
        draw->AddText(label, size, {pen.x + statsOffset + gap, pen.y}, white, stats);
}
}
