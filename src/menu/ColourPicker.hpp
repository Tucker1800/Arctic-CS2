#pragma once
#include "MenuTheme.hpp"
#include <algorithm>
#include <cmath>

namespace arctic_colour {
class PopupStyle {
public:
    explicit PopupStyle(float scale) {
        const auto accent = arctic_theme::Accent();
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {14 * scale, 14 * scale});
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 12 * scale);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, scale);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6 * scale);
        ImGui::PushStyleVar(ImGuiStyleVar_SelectableRounding, 7 * scale);
        ImGui::PushStyleColor(ImGuiCol_PopupBg, arctic_theme::Surface(1.4f));
        ImGui::PushStyleColor(ImGuiCol_Border, arctic_theme::Tone(accent, 1.f, .65f));
        ImGui::PushStyleColor(ImGuiCol_SliderGrab, accent);
        ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, accent);
        const auto height = ImGui::GetMainViewport()->WorkSize.y;
        ImGui::SetNextWindowSizeConstraints({264 * scale, 0}, {264 * scale, std::max(1.f, height - 24 * scale)});
    }
    ~PopupStyle() { ImGui::PopStyleColor(4); ImGui::PopStyleVar(5); }
    PopupStyle(const PopupStyle&) = delete;
    PopupStyle& operator=(const PopupStyle&) = delete;
};

inline bool Draw(float* rgba, float scale, bool opacity, const float* defaults = nullptr) {
    const auto key = ImGui::GetID("##opening-colour");
    auto* storage = ImGui::GetStateStorage();
    if (!defaults && ImGui::IsWindowAppearing())
        for (int channel = 0; channel < 4; ++channel) storage->SetFloat(key + channel, rgba[channel]);

    ImGui::SetNextItemWidth(-1);
    auto flags = ImGuiColorEditFlags_PickerHueBar | ImGuiColorEditFlags_InputRGB |
        ImGuiColorEditFlags_DisplayRGB | ImGuiColorEditFlags_DisplayHSV | ImGuiColorEditFlags_DisplayHex |
        ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_NoOptions;
    if (!opacity) flags |= ImGuiColorEditFlags_NoAlpha;
    bool changed = ImGui::ColorPicker4("##colour", rgba, flags);

    if (opacity) {
        ImGui::TextUnformatted("Opacity");
        ImGui::SetNextItemWidth(-1);
        float percent = rgba[3] * 100.f;
        if (ImGui::SliderFloat("##opacity", &percent, 0.f, 100.f, "%.1f%%", ImGuiSliderFlags_AlwaysClamp)) {
            rgba[3] = percent / 100.f;
            changed = true;
        }
    }
    ImGui::SeparatorText("Accent presets");
    struct Preset { const char* name; unsigned rgb; };
    constexpr Preset presets[] = {
        {"Arctic Pink", 0xE91E63}, {"Rose", 0xD76A8B}, {"Violet", 0xA078D6},
        {"Ice", 0x78B8D8}, {"Mint", 0x62BFA5}
    };
    for (const auto& preset : presets) {
        const auto tint = arctic_theme::Rgb(preset.rgb);
        const bool selected = std::abs(rgba[0] - tint.x) < .002f &&
            std::abs(rgba[1] - tint.y) < .002f && std::abs(rgba[2] - tint.z) < .002f;
        const auto pos = ImGui::GetCursorScreenPos();
        ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, {.15f, .5f});
        if (ImGui::Selectable(preset.name, selected, ImGuiSelectableFlags_NoAutoClosePopups, {0, 23 * scale})) {
            rgba[0] = tint.x; rgba[1] = tint.y; rgba[2] = tint.z;
            changed = true;
        }
        ImGui::PopStyleVar();
        const ImVec2 centre{pos.x + 10 * scale, pos.y + 11.5f * scale};
        ImGui::GetWindowDrawList()->AddCircleFilled(centre, 6 * scale, ImGui::GetColorU32(tint));
    }
    if (ImGui::Button("Reset colour")) {
        for (int channel = 0; channel < (opacity ? 4 : 3); ++channel)
            rgba[channel] = defaults ? defaults[channel] : storage->GetFloat(key + channel, rgba[channel]);
        changed = true;
    }
    return changed;
}
}
