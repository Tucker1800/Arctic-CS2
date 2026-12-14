#pragma once
#include "imgui.h"
#include <string>

// Shared menu typography entry point. The menu is flat text; the black ring is
// applied on ESP labels instead (see esp_style::OutlinedLabel).
namespace arctic_ui {
inline constexpr ImU32 kInk = IM_COL32(255, 255, 255, 255);
inline ImFont* headingFont = nullptr;

// Display-only casing: keep the original widget IDs and navigation labels.
inline std::string UppercaseTitle(const char* label) {
    std::string result = label ? label : "";
    for (char& c : result)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    return result;
}

inline void Text(ImDrawList* draw, ImFont* font, float size, ImVec2 at, ImU32 colour, const char* text) {
    if (!draw || !font || !text || !*text) return;
    draw->AddText(font, size, at, colour, text);
}

inline void Text(ImDrawList* draw, ImVec2 at, ImU32 colour, const char* text) {
    Text(draw, ImGui::GetFont(), ImGui::GetFontSize(), at, colour, text);
}
}
