#pragma once
#include "ArcticUiControls.hpp"
#include "ColourPicker.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace colour_surface {
template <class Options, class Reveal> bool Draw(Options& look, ImVec4& accent, float scale, Reveal reveal) {
    bool modified = false;
    const auto choice = [&](const char* id, const char* label, int& value, const char* const* labels, int count) {
        ImGui::PushID(id);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine();
        const float width = std::max(95.f * scale, ImGui::GetWindowWidth() * .48f);
        ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - width);
        const auto at = ImGui::GetCursorScreenPos();
        const float height = ImGui::GetFrameHeight();
        if (arctic_ui::DropdownButton("value", labels[std::clamp(value, 0, count - 1)], width, scale))
            ImGui::OpenPopup("options");
        if (arctic_ui::BeginDropdownPopup("options", at, width, height, scale)) {
            for (int i = 0; i < count; ++i)
                if (ImGui::Selectable(labels[i], value == i)) {
                    value = i;
                    modified = true;
                }
            arctic_ui::EndDropdownPopup();
        }
        reveal(label);
        ImGui::PopID();
    };
    const auto slider = [&](const char* id, const char* label, float& value, float low, float high,
                            bool percent = false) {
        ImGui::PushID(id);
        ImGui::TextUnformatted(label);
        const auto at = ImGui::GetItemRectMin();
        float display = percent ? value * 100.f : value;
        const float min = percent ? low * 100.f : low, max = percent ? high * 100.f : high;
        char text[24];
        std::snprintf(text, sizeof(text), percent ? "%.0f%%" : "%.2f", display);
        bool changed = arctic_ui::SliderValue("number", text,
                                              {ImGui::GetWindowPos().x + ImGui::GetWindowWidth() - 18 * scale, at.y},
                                              scale, ImGui::GetColorU32(ImGuiCol_Text), &display, min, max);
        ImGui::SetNextItemWidth(-1);
        changed |= arctic_ui::SliderFloat("##slider", &display, min, max, scale);
        if (changed) {
            value = percent ? display * .01f : display;
            modified = true;
        }
        reveal(label);
        ImGui::PopID();
    };
    const char* accents[] = {"Custom", "Arctic pink", "Ice blue", "Violet", "Mint", "Amber", "White"};
    constexpr unsigned colours[] = {0, 0xFF0066, 0x359EFF, 0xA578FF, 0x46D6AD, 0xFFBD59, 0xE5E7EB};
    int preset = 0;
    const auto current = accent;
    for (int i = 1; i < 7; ++i) {
        const auto c = arctic_theme::Rgb(colours[i]);
        if (std::abs(c.x - current.x) < .002f && std::abs(c.y - current.y) < .002f && std::abs(c.z - current.z) < .002f)
            preset = i;
    }
    const int oldPreset = preset;
    choice("accentPreset", "Accent preset", preset, accents, 7);
    if (preset != oldPreset && preset)
        accent = arctic_theme::Rgb(colours[preset]);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Accent colour");
    ImGui::SameLine();
    ImGui::SetCursorPosX(ImGui::GetWindowWidth() - 42 * scale);
    if (arctic_ui::MoreButton("##accentColour", ImGui::GetCursorScreenPos(), scale))
        ImGui::OpenPopup("##menuColourPicker");
    reveal("Accent colour");
    reveal("Modify menu colour");
    {
        arctic_colour::PopupStyle pickerStyle(scale);
        if (ImGui::BeginPopup("##menuColourPicker")) {
            auto& colour = accent;
            constexpr float defaults[] = {1, 0, .4f, 1};
            if (arctic_colour::Draw(&colour.x, scale, false, defaults))
                modified = true;
            ImGui::EndPopup();
        }
    }
    float transparency = 1.f - look.opacity;
    slider("opacity", "Panel transparency", transparency, 0.f, .65f, true);
    look.opacity = 1.f - transparency;
    const char* backgrounds[] = {"Plain", "Gradient", "Grid", "Hex", "Diagonal", "Dots", "Diamonds", "Crosshatch"};
    choice("background", "Background style", look.background, backgrounds, 8);
    slider("backgroundTransparency", "Background transparency", look.backgroundTransparency, 0.f, 1.f, true);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Background colour");
    ImGui::SameLine();
    ImGui::SetCursorPosX(ImGui::GetWindowWidth() - 42 * scale);
    if (arctic_ui::MoreButton("##backgroundColour", ImGui::GetCursorScreenPos(), scale))
        ImGui::OpenPopup("##backgroundColourPicker");
    reveal("Background colour");
    {
        arctic_colour::PopupStyle pickerStyle(scale);
        if (ImGui::BeginPopup("##backgroundColourPicker")) {
            ImVec4 colour(look.backgroundR, look.backgroundG, look.backgroundB, 1.f);
            constexpr float defaults[] = {.24f, .24f, .26f, 1.f};
            if (arctic_colour::Draw(&colour.x, scale, false, defaults)) {
                look.backgroundR = colour.x;
                look.backgroundG = colour.y;
                look.backgroundB = colour.z;
                modified = true;
            }
            ImGui::EndPopup();
        }
    }
    slider("rounding", "Corner rounding", look.rounding, 0, 20);
    return modified;
}
} // namespace colour_surface
