#pragma once
#include <imgui.h>
#include "../src/ui/PresentationTheme.hpp"

namespace ui {

// Change MENU_SCALE and the entire menu rescales. Nothing else to touch.
inline constexpr float MENU_SCALE  = 1.0f;

inline constexpr float ROW_H       = 32.f * MENU_SCALE;
inline constexpr float ROW_GAP     = (arctic_presentation::ControlGap) * MENU_SCALE;
inline constexpr float GROUP_GAP   = 20.f * MENU_SCALE;
inline constexpr float CARD_PAD    = (arctic_presentation::Padding) * MENU_SCALE;
inline constexpr float CARD_GUTTER = (arctic_presentation::ColumnGap) * MENU_SCALE;
inline constexpr float CARD_RADIUS = (arctic_presentation::PanelRadius) * MENU_SCALE;
inline constexpr float VALUE_W     = 52.f * MENU_SCALE;
inline constexpr float CTRL_W      = 200.f * MENU_SCALE;
inline constexpr float TRACK_H     = (arctic_presentation::TrackHeight) * MENU_SCALE;
inline constexpr float THUMB_D     = (arctic_presentation::ThumbDiameter) * MENU_SCALE;
inline constexpr float TOGGLE_W    = (arctic_presentation::SwitchWidth) * MENU_SCALE;
inline constexpr float TOGGLE_H    = (arctic_presentation::SwitchHeight) * MENU_SCALE;
inline constexpr float TOGGLE_KNOB = (arctic_presentation::SwitchKnob) * MENU_SCALE;
inline constexpr float LIST_H      = 232.f * MENU_SCALE;
inline constexpr float SWATCH_W    = 28.f * MENU_SCALE;
inline constexpr float SWATCH_H    = 20.f * MENU_SCALE;
inline constexpr float DOTS_W      = 24.f * MENU_SCALE;
inline constexpr float DOT_GAP     =  8.f * MENU_SCALE;

inline constexpr ImU32 COL_CARD    = arctic_presentation::Packed(arctic_presentation::Panel);
inline constexpr ImU32 COL_TRACK   = IM_COL32(0x26,0x26,0x2B,0xFF);
inline constexpr ImU32 COL_KNOB    = IM_COL32(0xE7,0xE7,0xEA,0xFF);
inline constexpr ImU32 COL_LABEL   = arctic_presentation::Packed(arctic_presentation::Text);
inline constexpr ImU32 COL_VALUE   = arctic_presentation::Packed(arctic_presentation::Secondary);
inline constexpr ImU32 COL_HEADER  = arctic_presentation::Packed(arctic_presentation::Text);

inline void PushMetrics() {
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,   ImVec2(0.f, ROW_GAP));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,  ImVec2(8.f, 8.f));
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding,   ImVec2(8.f, 0.f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, CARD_RADIUS);
}
inline void PopMetrics() { ImGui::PopStyleVar(4); }

} // namespace ui
