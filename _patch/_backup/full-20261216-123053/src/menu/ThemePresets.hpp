#pragma once
#include "src/menu/MenuTheme.hpp"
#include <array>
#include <string_view>

namespace arctic_theme {
struct ThemePreset {
    std::string_view name;
    ImVec4 accent;
};

// Keep the existing pink-and-charcoal appearance as the default.
// These presets only change the accent, never ESP colours or host ImGui state.
inline const std::array<ThemePreset, 5>& Presets() {
    static constexpr std::array<ThemePreset, 5> presets{{
        {"Arctic Pink", Rgb(0xFF0066)},
        {"Rose", Rgb(0xD76A8B)},
        {"Violet", Rgb(0xA078D6)},
        {"Ice", Rgb(0x78B8D8)},
        {"Mint", Rgb(0x62BFA5)}
    }};
    return presets;
}

inline bool ApplyPreset(std::string_view name) {
    for (const auto& preset : Presets()) {
        if (preset.name == name) {
            MenuColour() = preset.accent;
            return true;
        }
    }
    return false;
}
} // namespace arctic_theme
