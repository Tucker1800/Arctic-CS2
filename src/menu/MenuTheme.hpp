#pragma once
#include "MenuRgb.hpp"
#include "Appearance.hpp"
#include <algorithm>

namespace arctic_theme {
inline bool rgbEnabled = false;
inline constexpr ImVec4 Rgb(unsigned hex) {
    return {float((hex >> 16) & 255) / 255.f, float((hex >> 8) & 255) / 255.f, float(hex & 255) / 255.f, 1.f};
}
// Brace-initialised at namespace scope: constant-initialised into .data, so the
// value is correct even when CRT initialisers never run in this image.
inline ImVec4 menuColour{1.f, 0.f, .4f, 1.f}; // 0xFF0066
inline ImVec4& MenuColour() {
    return menuColour;
}
inline ImVec4 Accent() {
    if (rgbEnabled || appearance::options.accentEffect == 2)
        return Spectrum();
    auto colour = MenuColour();
    const auto effect = appearance::options.accentEffect;
    if (effect == 1) {
        const float amount = .7f + .3f * float((std::sin(ImGui::GetTime() * 1.7) + 1) * .5);
        colour.x *= amount;
        colour.y *= amount;
        colour.z *= amount;
    } else if (effect == 3) {
        float h, s, v;
        ImGui::ColorConvertRGBtoHSV(colour.x, colour.y, colour.z, h, s, v);
        h += float(ImGui::GetTime() / 90.);
        h -= std::floor(h);
        ImGui::ColorConvertHSVtoRGB(h, s, v, colour.x, colour.y, colour.z);
    }
    return colour;
}
inline ImVec4 HoverAccent() {
    const auto colour = Accent();
    return {colour.x + (1.f - colour.x) * .12f, colour.y + (1.f - colour.y) * .12f, colour.z + (1.f - colour.z) * .12f,
            1.f};
}
inline ImVec4 Translucent(ImVec4 colour, float opacity = .96f) {
    colour.w = opacity;
    return colour;
}
inline ImVec4 Button() {
    return Rgb(0x222225);
}
inline ImVec4 Input() {
    return Rgb(0x202023);
}
inline ImVec4 Header() {
    return Rgb(0x171719);
}
inline ImVec4 Panel() {
    return Rgb(0x18181B);
}
inline ImVec4 Toggle() {
    return Accent();
}
inline ImVec4 Tone(ImVec4 c, float factor, float alpha = 1.f) {
    return {std::clamp(c.x * factor, 0.f, 1.f), std::clamp(c.y * factor, 0.f, 1.f), std::clamp(c.z * factor, 0.f, 1.f),
            alpha};
}
inline ImVec4 Border() {
    return appearance::options.border ? Tone(Accent(), .7f) : Rgb(0x343438);
}
inline ImVec4 Text() {
    return Rgb(0xF2F2F4);
}
inline ImVec4 Muted() {
    return Rgb(0x99999F);
}
inline ImVec4 Surface(float factor = 1.f) {
    return Tone(Rgb(0x101012), factor);
}
inline ImVec4 TabSurface() {
    return Tone(Accent(), .20f);
}
inline void BorderGlow(ImDrawList* draw, ImVec2 min, ImVec2 max, float rounding, float scale) {
    if (appearance::options.border != 2)
        return;
    for (int i = 4; i > 0; --i) {
        const float inset = i * scale;
        draw->AddRect({min.x - inset, min.y - inset}, {max.x + inset, max.y + inset},
                      ImGui::GetColorU32(Translucent(Accent(), appearance::options.glow * .045f)), rounding + inset, 0,
                      2.f * scale);
    }
}
inline void Background(ImDrawList* draw, ImVec2 min, ImVec2 max, float scale) {
    const int style = appearance::options.background;
    if (style == 0)
        return;
    draw->PushClipRect(min, max, true);
    const auto ink = ImGui::GetColorU32(Translucent(Accent(), .06f * appearance::options.opacity));
    if (style == 1) {
        draw->AddRectFilledMultiColor(min, max, ink, 0, 0, ink);
    } else if (style == 2) {
        const float step = 26.f * scale;
        for (float x = min.x; x < max.x; x += step)
            draw->AddLine({x, min.y}, {x, max.y}, ink);
        for (float y = min.y; y < max.y; y += step)
            draw->AddLine({min.x, y}, {max.x, y}, ink);
    } else {
        const float radius = 18.f * scale, dy = radius * 1.7320508f;
        int column = 0;
        for (float x = min.x; x < max.x + radius; x += radius * 1.5f, ++column)
            for (float y = min.y + (column % 2) * dy * .5f; y < max.y + dy; y += dy) {
                ImVec2 points[6];
                for (int i = 0; i < 6; ++i) {
                    const float angle = i * 1.04719755f;
                    points[i] = {x + std::cos(angle) * radius, y + std::sin(angle) * radius};
                }
                draw->AddPolyline(points, 6, ink, ImDrawFlags_Closed, scale);
            }
    }
    draw->PopClipRect();
}
// Scoped per menu frame; the game's ImGui state is restored afterwards.
struct Scope {
    float oldFontScale;
    Scope() : oldFontScale(ImGui::GetStyle().FontScaleMain) {
        ImGui::GetStyle().FontScaleMain *= appearance::options.fontScale;
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, appearance::Round(7.f));
        const auto spacing = ImGui::GetStyle().ItemSpacing;
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(spacing.x, spacing.y * appearance::Density()));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.f);
        ImGui::PushStyleColor(ImGuiCol_Text, Text());
        ImGui::PushStyleColor(ImGuiCol_TextDisabled, Muted());
        ImGui::PushStyleColor(ImGuiCol_Border, Border());
        ImGui::PushStyleColor(ImGuiCol_Separator, Border());
        ImGui::PushStyleColor(ImGuiCol_Button, Button());
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Tone(Button(), 1.2f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, Tone(Button(), 1.4f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, Input());
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, Tone(Button(), 1.3f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, Tone(Button(), 1.7f));
        ImGui::PushStyleColor(ImGuiCol_SliderGrab, Accent());
        ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, HoverAccent());
        ImGui::PushStyleColor(ImGuiCol_Header, Translucent(Accent(), .20f));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, Translucent(Accent(), .30f));
        ImGui::PushStyleColor(ImGuiCol_HeaderActive, Translucent(Accent(), .42f));
        ImGui::PushStyleColor(ImGuiCol_NavCursor, Accent());
        ImGui::PushStyleColor(ImGuiCol_CheckMark, Accent());
        ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, Tone(Accent(), 1.f, .32f));
        ImGui::PushStyleColor(ImGuiCol_PopupBg, Panel());
        ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, Translucent(Panel(), .2f));
        ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, Translucent(Accent(), .45f));
        ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, Translucent(Accent(), .75f));
        ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, Accent());
    }
    ~Scope() {
        ImGui::GetStyle().FontScaleMain = oldFontScale;
        ImGui::PushFont(ImGui::GetFont(), 0.f);
        ImGui::PopFont();
        ImGui::PopStyleColor(23);
        ImGui::PopStyleVar(3);
    }
};
} // namespace arctic_theme
