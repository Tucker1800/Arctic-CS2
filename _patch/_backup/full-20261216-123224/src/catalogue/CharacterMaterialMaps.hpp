#pragma once
#include "Catalogue_Images.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace catalogue_images {
// Screen-space lighting maps for the PNG preview, generated once at texture load.
// The silhouette and original alpha stay aligned across every material variant.
inline void BuildCharacterMap(std::vector<unsigned char>& rgba, std::size_t width, std::size_t height,
                              CharacterMap map) {
    if (map == CharacterMap::Colour || !width || !height || rgba.size() != width * height * 4)
        return;
    const auto original = rgba;
    const auto luminance = [&](std::size_t index) {
        return (original[index] * .2126f + original[index + 1] * .7152f + original[index + 2] * .0722f) / 255.f;
    };
    const auto alpha = [&](int x, int y) {
        return x < 0 || y < 0 || x >= int(width) || y >= int(height)
                   ? 0.f
                   : original[(std::size_t(y) * width + x) * 4 + 3] / 255.f;
    };
    for (std::size_t y = 0; y < height; ++y) {
        for (std::size_t x = 0; x < width; ++x) {
            const auto i = (y * width + x) * 4;
            if (map == CharacterMap::Diffuse) {
                const auto shade = static_cast<unsigned char>(255.f * (.26f + .74f * std::sqrt(luminance(i))));
                rgba[i] = rgba[i + 1] = rgba[i + 2] = shade;
                continue;
            }
            float strength = 0.f;
            if (map == CharacterMap::Specular) {
                const float light = luminance(i);
                const float normal = x ? std::max(0.f, light - luminance(i - 4)) : 0.f;
                strength = std::clamp(.3f + std::sqrt(light) * .7f + normal * 1.8f, 0.f, 1.f);
            } else if (map == CharacterMap::Rim) {
                float inside = 1.f;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        if (dx || dy)
                            inside = std::min(inside, alpha(int(x) + dx * 5, int(y) + dy * 5));
                strength = 1.f - inside;
            }
            rgba[i] = rgba[i + 1] = rgba[i + 2] = 255;
            rgba[i + 3] = static_cast<unsigned char>(original[i + 3] * strength);
        }
    }
}
} // namespace catalogue_images
