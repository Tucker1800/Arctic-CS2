#pragma once
#include "imgui.h"

// Shared presentation tokens for every Arctic menu page.
namespace arctic_presentation {
inline constexpr unsigned Background = 0x111113, Panel = 0x171719,
    Border = 0x27272A, Text = 0xF5F5F5, Secondary = 0xA0A0A5, Divider = 0x29292D;
inline constexpr float WindowRadius = 22.f, PanelRadius = 9.f, ControlRadius = 5.f;
inline constexpr float Padding = 14.f, ColumnGap = 18.f, StackGap = 16.f,
    ControlGap = 8.f, AccentWidth = 3.f, BorderWidth = 1.f;
inline constexpr float TrackHeight = 3.f, ThumbDiameter = 10.f,
    SwitchWidth = 34.f, SwitchHeight = 18.f, SwitchKnob = 14.f;
inline constexpr float LabelSize = 16.f, HeadingSize = 18.f, FadeHeight = 18.f;
inline constexpr ImU32 Packed(unsigned hex, unsigned alpha = 255) {
    return IM_COL32((hex>>16)&255,(hex>>8)&255,hex&255,alpha);
}
inline ImVec4 Colour(unsigned hex, float alpha = 1.f) {
    return {float((hex >> 16) & 255)/255.f,float((hex >> 8) & 255)/255.f,float(hex & 255)/255.f,alpha};
}
}
