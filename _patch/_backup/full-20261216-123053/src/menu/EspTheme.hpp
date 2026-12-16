#pragma once
#include <algorithm>
#include <array>
#include <cstddef>

namespace arctic_esp_theme {
using Colour = std::array<float, 4>;
inline constexpr Colour Pink{1.f, 0.f, .4f, 1.f};

constexpr Colour Shade(Colour base, float amount, float alpha = 1.f) {
    const float mix = std::clamp(amount, -1.f, 1.f);
    for (std::size_t channel = 0; channel < 3; ++channel) {
        const float source = std::clamp(base[channel], 0.f, 1.f);
        base[channel] = mix >= 0.f ? source + (1.f - source) * mix : source * (1.f + mix);
    }
    base[3] = std::clamp(alpha, 0.f, 1.f);
    return base;
}

constexpr Colour Variant(Colour base, std::size_t index) {
    constexpr std::array amounts{0.f, .43f, .21f, .66f, .32f, -.15f, .54f, .12f, .75f, .49f, .26f, -.08f};
    return Shade(base, amounts[index % amounts.size()]);
}
}
