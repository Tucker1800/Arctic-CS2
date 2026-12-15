#pragma once
#include "MenuFonts.hpp"
#include "src/menu/Typography.hpp"
#include "../../tools/ui_rows.h"

// Identical physical control dimensions in each menu, independent of its canvas units.
namespace arctic_controls {
inline constexpr float ReferenceScale = ui::MENU_SCALE;
inline constexpr float LabelSize = arctic_presentation::LabelSize;
inline constexpr float SwitchWidth = ui::TOGGLE_W;
inline constexpr float SwitchHeight = ui::TOGGLE_H;
inline constexpr float FrameHeight = ui::ROW_H - ui::ROW_GAP;
inline constexpr float RowPitch = ui::ROW_H;
inline constexpr float PageTitleSize = 24.f;
inline constexpr float RowGap = ui::ROW_GAP;
inline constexpr float ControlWidth = ui::CTRL_W;
inline constexpr float CardPadding = ui::CARD_PAD;
inline constexpr float CardGutter = ui::CARD_GUTTER;
inline constexpr float CardRadius = ui::CARD_RADIUS;
inline constexpr float ListHeight = ui::LIST_H;
inline constexpr float ToggleInset = 2.f;
inline float layoutScale = ReferenceScale;
inline float scale = ReferenceScale;
inline float contentFactor = 1.f;
inline bool compactRows = false;
inline float RowUnits() { return compactRows ? 23.f : RowPitch; }
inline float FrameUnits() { return compactRows ? 18.f : FrameHeight; }
inline float ContentFactor() { return contentFactor; }
// Visuals reference: one shared control font and eight-unit item spacing.
inline float BodyFontSize() { return LabelSize * scale; }
inline ImVec2 BodySpacing(float density = 1.f) {
    return {arctic_presentation::ControlGap * layoutScale,
            arctic_presentation::ControlGap * layoutScale * density};
}
inline float Grid(float units) { return units * scale / ui::MENU_SCALE; }
inline float LayoutGrid(float units) { return units * layoutScale / ui::MENU_SCALE; }
inline float SwitchTop(float rowTop) { return rowTop + Grid((RowUnits() - SwitchHeight) * .5f); }
inline float titleScale = .75f;

inline void SetScale(float menuScale, float menuReference, float featureSize = 1.f) {
    layoutScale = ReferenceScale * menuScale / menuReference;
    contentFactor = std::clamp(featureSize, .75f, 1.f);
    scale = layoutScale * contentFactor;
    titleScale = menuScale;
}
inline void PageTitle(ImDrawList* draw, ImFont* font, ImVec2 marker, const char* title,
                      const char* subtitle, ImU32 accent, ImU32 text) {
    font = menu_fonts::Or(menu_fonts::faces.brand, font);
    marker.y += 6.f * titleScale;
    const float textLeft = marker.x + 17.f * titleScale;
    draw->AddRectFilled(marker, {marker.x + 3.f * titleScale, marker.y + 26.f * titleScale}, accent);
    const float fontSize = PageTitleSize * titleScale;
    const auto displayTitle = arctic_ui::UppercaseTitle(title);
    const float textHeight = font->CalcTextSizeA(fontSize, 10000.f, 0.f, displayTitle.c_str()).y;
    const float titleY = marker.y + (26.f * titleScale - textHeight) * .5f;
    arctic_ui::Text(draw,font, fontSize, {textLeft, titleY}, text, displayTitle.c_str());
    arctic_ui::Text(draw,menu_fonts::Or(menu_fonts::faces.secondary, font), 12.f * titleScale, {textLeft, marker.y + 28.f * titleScale},
                  ImGui::GetColorU32(ImGuiCol_TextDisabled), subtitle);
}
inline float RightEdge() {
    return ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
}
inline ImVec2 SwitchAt(float y) {
    return {RightEdge() - SwitchWidth * scale, y};
}
inline ImVec2 MoreAt(ImVec2 toggle) {
    return {toggle.x - Grid(ui::DOTS_W + ui::DOT_GAP), toggle.y};
}
}
