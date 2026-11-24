#pragma once
#include "src/catalogue/Catalogue_Images.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>

namespace chams_preview {
inline ImVec4 Mix(ImVec4 a, ImVec4 b, float t) {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w};
}

// These maps approximate material lighting on the existing photograph. They do
// not replace native materials or assume that the photograph contains normals.
inline void Draw(ImDrawList* draw, ImVec2 min, ImVec2 max, int style, ImVec4 colour, ImVec4 glow, bool hidden,
                 float scale, bool animate) {
    using catalogue_images::CharacterMap;
    const auto mask = catalogue_images::GetVisualsCharacterMask();
    if (!mask || (colour.w <= 0.f && (style != 3 || glow.w <= 0.f)))
        return;
    const auto image = [&](ImTextureID texture, ImVec4 tint, float dx = 0.f, float dy = 0.f) {
        if (texture)
            draw->AddImage(texture, {min.x + dx, min.y + dy}, {max.x + dx, max.y + dy}, {0, 0}, {1, 1},
                           ImGui::ColorConvertFloat4ToU32(tint));
    };
    if (style == 1) {
        image(mask, colour);
        return;
    }
    if (style == 8) {
        const auto rim = catalogue_images::GetVisualsCharacterMap(CharacterMap::Rim);
        ImVec4 soft = colour;
        soft.w *= .22f;
        for (int i = 0; i < 8; ++i) {
            const float angle = i * .78539816f;
            image(rim, soft, std::cos(angle) * .7f * scale, std::sin(angle) * .7f * scale);
        }
        // Leave the visible photograph underneath; show only the edge through a wall.
        image(rim, colour);
        return;
    }
    if (style == 6) {
        const auto diffuse = catalogue_images::GetVisualsCharacterMap(CharacterMap::Diffuse);
        image(diffuse ? diffuse : mask, colour);
        return;
    }
    if (style == 3) {
        const auto rim = catalogue_images::GetVisualsCharacterMap(CharacterMap::Rim);
        for (int ring = 3; ring > 0; --ring) {
            ImVec4 halo = glow;
            halo.w *= .035f * (4 - ring);
            for (int i = 0; i < 8; ++i) {
                const float angle = i * .78539816f, radius = ring * 1.15f * scale;
                image(rim ? rim : mask, halo, std::cos(angle) * radius, std::sin(angle) * radius);
            }
        }
        image(mask, colour);
        ImVec4 edge = glow;
        edge.w *= .75f;
        image(rim, edge);
        return;
    }
    if (style != 5)
        return;

    const auto diffuse = catalogue_images::GetVisualsCharacterMap(CharacterMap::Diffuse);
    ImVec4 metal = colour;
    metal.x *= .55f;
    metal.y *= .55f;
    metal.z *= .55f;
    image(diffuse ? diffuse : mask, metal);
    const auto specular = catalogue_images::GetVisualsCharacterMap(CharacterMap::Specular);
    if (!specular)
        return;
    float hue, saturation, value;
    ImGui::ColorConvertRGBtoHSV(colour.x, colour.y, colour.z, hue, saturation, value);
    const float phase = animate ? float(std::fmod(ImGui::GetTime(), 120.0)) * .3f : 0.f;
    constexpr int bands = 24;
    for (int band = 0; band < bands; ++band) {
        const float y0 = float(band) / bands, y1 = float(band + 1) / bands;
        const int first = draw->VtxBuffer.Size;
        draw->AddImage(specular, {min.x, min.y + (max.y - min.y) * y0}, {max.x, min.y + (max.y - min.y) * y1}, {0, y0},
                       {1, y1});
        for (int i = first; i < draw->VtxBuffer.Size; ++i) {
            auto& vertex = draw->VtxBuffer[i];
            const float x = (vertex.pos.x - min.x) / std::max(1.f, max.x - min.x);
            const float y = (vertex.pos.y - min.y) / std::max(1.f, max.y - min.y);
            const float sheen = std::pow(std::max(0.f, std::cos(x * 3.4f - y * 2.8f + phase)), 8.f);
            ImVec4 iridescence;
            const float shifted = hue + .08f * std::sin(y * 7.f + phase);
            ImGui::ColorConvertHSVtoRGB(shifted - std::floor(shifted), saturation * .55f, 1.f, iridescence.x,
                                        iridescence.y, iridescence.z);
            iridescence.w = colour.w;
            ImVec4 highlight = Mix(iridescence, {1, 1, 1, 1}, .55f + sheen * .4f);
            highlight.w *= (hidden ? .8f : 1.f) * (.3f + sheen * .7f);
            vertex.col = ImGui::ColorConvertFloat4ToU32(highlight);
        }
    }
}
} // namespace chams_preview
