#pragma once
#include "MenuFonts.hpp"
#include "src/menu/Typography.hpp"
#include "NestedSidebar.hpp"

namespace arctic_tabs {
enum class Icon { Player, World, View, Effects, Profiles, Appearance, Global, Target, None };

inline void DrawIcon(ImDrawList* draw, Icon icon, ImVec2 centre, float scale, ImU32 colour) {
    constexpr ImWchar glyphs[] = {0xf007, 0xf0ac, 0xf06e, 0xf0e7, 0xf15c, 0xf53f, 0xf013, 0xf05b};
    static_assert(IM_ARRAYSIZE(glyphs) == static_cast<int>(Icon::None));
    const int index = static_cast<int>(icon);
    if (index >= 0 && index < IM_ARRAYSIZE(glyphs) &&
        menu_fonts::Icon(draw, centre, 21.f * scale, colour, glyphs[index])) return;
    const auto p = [&](float x, float y) { return ImVec2(centre.x + x * scale, centre.y + y * scale); };
    const auto line = [&](float x, float y, float u, float v) {
        draw->AddLine(p(x, y), p(u, v), colour, 1.6f * scale);
    };
    switch (icon) {
    case Icon::None:
        break;
    case Icon::Target:
        draw->AddCircle(centre,8*scale,colour,28,1.6f*scale);
        draw->AddCircleFilled(centre,1.5f*scale,colour);
        line(-12,0,-5,0); line(5,0,12,0); line(0,-12,0,-5); line(0,5,0,12);
        break;
    case Icon::Global:
        draw->AddCircle(centre, 10 * scale, colour, 28, 1.6f * scale);
        draw->AddEllipse(centre, {4.5f * scale, 10 * scale}, colour, 0, 28, 1.6f * scale);
        line(-9, 0, 9, 0);
        line(-8, -5, 8, -5);
        line(-8, 5, 8, 5);
        break;
    case Icon::Player:
        draw->AddCircle(p(0, -6), 4.2f * scale, colour, 20, 1.6f * scale);
        draw->AddBezierCubic(p(-8, 8), p(-8, 0), p(8, 0), p(8, 8), colour, 1.6f * scale);
        break;
    case Icon::World:
        line(0, -10, 9, -5);
        line(9, -5, 9, 6);
        line(9, 6, 0, 11);
        line(0, 11, -9, 6);
        line(-9, 6, -9, -5);
        line(-9, -5, 0, -10);
        line(-9, -5, 0, 0);
        line(9, -5, 0, 0);
        line(0, 0, 0, 11);
        break;
    case Icon::View:
        draw->AddEllipse(centre, {11 * scale, 7 * scale}, colour, 0, 32, 1.6f * scale);
        draw->AddCircle(centre, 3.5f * scale, colour, 24, 1.6f * scale);
        break;
    case Icon::Effects:
        for (int i = 0; i < 3; ++i) {
            const float y = i * 5.f;
            line(0, -10 + y, 11, -5 + y);
            line(11, -5 + y, 0, y);
            line(0, y, -11, -5 + y);
            line(-11, -5 + y, 0, -10 + y);
        }
        break;
    case Icon::Profiles:
        draw->AddRect(p(-8, -10), p(8, 10), colour, 2 * scale, 0, 1.6f * scale);
        line(-4, -4, 4, -4);
        line(-4, 1, 4, 1);
        line(-4, 6, 1, 6);
        break;
    case Icon::Appearance:
        draw->AddCircle(centre, 10 * scale, colour, 28, 1.6f * scale);
        draw->AddCircleFilled(p(-4, -3), 1.6f * scale, colour);
        draw->AddCircleFilled(p(4, -3), 1.6f * scale, colour);
        draw->AddCircleFilled(p(0, 4), 1.6f * scale, colour);
        break;
    }
}

inline bool Button(const char* label, Icon icon, ImVec2 min, ImVec2 max, bool selected, bool animate, float scale, float accentShade = 1.f) {
    ImGui::SetCursorScreenPos(min);
    const bool clicked = ImGui::InvisibleButton(label, {max.x - min.x, max.y - min.y}, ImGuiButtonFlags_EnableNav);
    const float target = selected ? 1.f : ImGui::IsItemHovered() ? .16f : 0.f;
    const float blend = arctic_sidebar::Transition(ImGui::GetID("tabHighlight"), target, animate);
    auto* draw = ImGui::GetWindowDrawList();
    const ImVec4 baseAccent = arctic_theme::Accent();
    const ImVec4 accent(baseAccent.x*accentShade,baseAccent.y*accentShade,baseAccent.z*accentShade,baseAccent.w);
    draw->AddRectFilled(min, max, ImGui::GetColorU32(arctic_theme::Header()), appearance::Round(9) * scale);
    draw->AddRect(min, max, ImGui::GetColorU32(arctic_theme::Border()), appearance::Round(9) * scale);
    if (appearance::options.tabStyle == 2) {
        if (blend > .001f)
            draw->AddLine({min.x, max.y}, {max.x, max.y},
                          ImGui::GetColorU32(arctic_theme::Translucent(accent, blend)), 3.f * scale);
    } else if (blend > .001f) {
        arctic_ui::SelectionGlow(draw, min, max, scale, 1.4f * blend * accentShade);
        if (appearance::options.tabStyle == 0)
            arctic_ui::GlassRect(draw, min, max, appearance::Round(9) * scale,
                                 arctic_theme::Tone(accent, .95f, blend),
                                 arctic_theme::Tone(accent, .76f, blend));
        const int first = draw->VtxBuffer.Size;
        draw->AddRect(min, max, ImGui::GetColorU32(arctic_theme::Tone(accent, 1.f, blend)),
                      appearance::Round(9) * scale);
        if (arctic_theme::rgbEnabled && accentShade == 1.f)
            arctic_theme::ShadeAccent(draw, first, 2.f);
    }
    const float fontSize = appearance::Font(14.f) * scale;
    const auto displayLabel = arctic_ui::UppercaseTitle(label);
    auto* tabFace = menu_fonts::Or(selected ? menu_fonts::faces.heading : menu_fonts::faces.label, ImGui::GetFont());
    const auto textSize = tabFace->CalcTextSizeA(fontSize, FLT_MAX, 0, displayLabel.c_str());
    const float iconWidth = icon == Icon::None ? 0.f : 32.f * scale;
    const float left = (min.x + max.x - textSize.x - iconWidth) * .5f;
    const float middle = (min.y + max.y) * .5f;
    const ImU32 ink = ImGui::GetColorU32(arctic_theme::Text());
    if (icon != Icon::None)
        DrawIcon(draw, icon, {left + 11 * scale, middle}, scale, ink);
    draw->PushClipRect(min, max, true);
    arctic_ui::Text(draw,tabFace, fontSize, {left + iconWidth, middle - textSize.y * .5f}, ink, displayLabel.c_str());
    draw->PopClipRect();
    if (selected && appearance::options.tabStyle == 0) {
        const float x = (min.x + max.x) * .5f;
        draw->AddTriangleFilled({x - 7 * scale, max.y}, {x + 7 * scale, max.y}, {x, max.y + 7 * scale},
                                ImGui::GetColorU32(accent));
    }
    return clicked;
}
} // namespace arctic_tabs
