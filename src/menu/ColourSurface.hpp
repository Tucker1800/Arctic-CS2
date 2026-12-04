#pragma once
#include "src/menu/Typography.hpp"
#include "ArcticUiControls.hpp"
#include "ColourPicker.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace colour_surface {
template <class Options, class Reveal> bool Draw(Options& look, ImVec4& accent, float scale, Reveal reveal) {
    bool modified = false;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {arctic_controls::Grid(ui::DOT_GAP), arctic_controls::Grid(ui::ROW_GAP)});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {ImGui::GetStyle().FramePadding.x,
        arctic_ui::ControlFramePaddingY()});
    const auto choice = [&](const char* id, const char* label, int& value, const char* const* labels, int count) {
        bool selected = false;
        ImGui::PushID(id);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine();
        const float width = std::min(arctic_controls::Grid(ui::CTRL_W), ImGui::GetContentRegionAvail().x);
        ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - width);
        const auto at = ImGui::GetCursorScreenPos();
        const float height = arctic_ui::DropdownHeight();
        if (arctic_ui::DropdownButton("value", labels[std::clamp(value, 0, count - 1)], width, scale))
            ImGui::OpenPopup("options");
        if (arctic_ui::BeginDropdownPopup("options", at, width, height, scale)) {
            for (int i = 0; i < count; ++i)
                if (ImGui::Selectable(labels[i], value == i)) {
                    value = i;
                    selected = true;
                    modified = true;
                }
            arctic_ui::EndDropdownPopup();
        }
        reveal(label);
        ImGui::PopID();
        return selected;
    };
    const auto slider = [&](const char* id, const char* label, float& value, float low, float high,
                            bool percent = false) {
        ImGui::PushID(id);
        float display = percent ? value * 100.f : value;
        const float min = percent ? low * 100.f : low, max = percent ? high * 100.f : high;
        char text[24];
        std::snprintf(text, sizeof(text), percent ? "%.0f%%" : "%.2f", display);
        const bool changed = arctic_ui::ScalarRow("##slider", "number", label, text, display, min, max,
                                                  scale, ImGui::GetColorU32(ImGuiCol_Text));
        if (changed) {
            value = percent ? display * .01f : display;
            modified = true;
        }
        reveal(label);
        ImGui::PopID();
    };
    const auto colourRow = [&](const char* id, const char* label, const char* popup, ImVec4 colour) {
        const auto at = ImGui::GetCursorScreenPos();
        const float frame = arctic_ui::DropdownHeight();
        const float right = at.x + ImGui::GetContentRegionAvail().x;
        const float textY = at.y + (frame - ImGui::GetFontSize()) * .5f;
        arctic_ui::Text(ImGui::GetWindowDrawList(),{at.x, textY}, ImGui::GetColorU32(ImGuiCol_Text), label);
        if (arctic_ui::ColourControls(id, {right, at.y + (frame - arctic_controls::Grid(ui::SWATCH_H)) * .5f}, colour, scale))
            ImGui::OpenPopup(popup);
        ImGui::SetCursorScreenPos(at);
        ImGui::Dummy({0, frame});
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
    const bool presetSelected = choice("accentPreset", "Accent preset", preset, accents, 7);
    if (preset != oldPreset && preset)
        accent = arctic_theme::Rgb(colours[preset]);
    if (presetSelected && preset == 0)
        ImGui::OpenPopup("##menuColourPicker");
    colourRow("##accentColour", "Accent colour", "##menuColourPicker", accent);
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
    colourRow("##backgroundColour", "Background colour", "##backgroundColourPicker", ImVec4(look.backgroundR, look.backgroundG, look.backgroundB, 1.f));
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
    look.fontScale = std::clamp(look.fontScale, .75f, 1.f);
    slider("featureSize", "Feature size", look.fontScale, .75f, 1.f, true);
    ImGui::PopStyleVar(2);
    return modified;
}
} // namespace colour_surface
