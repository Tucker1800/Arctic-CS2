#pragma once
#include "src/rage/RageSettings.hpp"
#ifdef _WIN32
#include "src/rage/RageBot.hpp"
#endif
#include "src/menu/ArcticUiControls.hpp"
#include "src/menu/PanelLayouts.hpp"
#include <cstdio>
#include <functional>

namespace rage {

struct PanelInfo { const char* id; int column; float rows; };
inline constexpr PanelInfo Panels[] = {{"##rageTargeting", 0, 22}, {"##rageAntiAim", 0, 12},
                                       {"##rageShooting", 1, 11}, {"##rageResolver", 1, 7}};
inline panel_layouts::Columns DefaultPanels() {
    panel_layouts::Columns result;
    for (const auto& panel : Panels) result[panel.column].push_back(panel.id);
    return result;
}
inline float PreferredHeight(const std::string& id, float rowHeight, float chrome) {
    for (const auto& panel : Panels) if (id == panel.id) return chrome + panel.rows * rowHeight;
    return chrome + rowHeight;
}

struct TabApi {
    float scale = 1.f;
    std::function<bool(const char*, const char*, int, int, int)> beginCard;
    std::function<void()> endCard;
    std::function<bool(const char*, const char*, bool&, void*, bool, bool, const char*, bool)> check;
    std::function<void(const char*)> reveal;
};

inline bool SliderRow(const char* id, const char* label, float& value,
                      float low, float high, const char* format, float scale) {
    char text[32];
    std::snprintf(text, sizeof(text), format, value);
    return arctic_ui::ScalarRow(id, id, label, text, value, low, high, scale,
                                ImGui::GetColorU32(ImGuiCol_Text));
}

inline void RenderTab(const TabApi& api) {
    const float scale = api.scale;

    if (api.beginCard("##rageTargeting", "Targeting", 0, 0, 1)) {
        api.check("rageEnabled", "Enable Ragebot", settings.enabled, nullptr, true, true, nullptr, false);
        api.reveal("Enable Ragebot");

        if (ImGui::Button("Rage key...", ImVec2(-1, arctic_ui::DropdownHeight())))
            ImGui::OpenPopup("##rageKey");
        if (ImGui::BeginPopup("##rageKey")) {
            for (int key = ImGuiKey_NamedKey_BEGIN; key <= ImGuiKey_MouseX2; ++key) {
                if (key >= ImGuiKey_GamepadStart && key < ImGuiKey_MouseLeft) continue;
                if (!ImGui::IsKeyPressed(static_cast<ImGuiKey>(key), false)) continue;
                settings.key = key;
                ImGui::CloseCurrentPopup();
                break;
            }
            ImGui::TextDisabled("Press any key, Esc cancels");
            if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        ImGui::TextDisabled("Bound: %s", ImGui::GetKeyName(static_cast<ImGuiKey>(settings.key)));

        const char* modes[] = {"On hold", "Toggle"};
        ImGui::Combo("##rageMode", &settings.mode, modes, IM_ARRAYSIZE(modes));

        SliderRow("##rageFov", "FOV", settings.fov, 1.f, 360.f, "%.0f deg", scale);
        api.reveal("FOV");
        SliderRow("##rageRange", "Max distance", settings.maxDistance, 5.f, 400.f, "%.0f m", scale);
        api.reveal("Max distance");

        ImGui::SeparatorText("Hitboxes");
        struct BoxRow { const char* label; std::uint32_t bit; };
        static constexpr BoxRow boxes[] = {
            {"Head", HitboxHead}, {"Neck", HitboxNeck}, {"Chest", HitboxChest},
            {"Stomach", HitboxStomach}, {"Pelvis", HitboxPelvis}};
        for (const auto& row : boxes) {
            bool on = (settings.hitboxes & row.bit) != 0;
            if (ImGui::Checkbox(row.label, &on))
                settings.hitboxes = on ? (settings.hitboxes | row.bit)
                                       : (settings.hitboxes & ~row.bit);
        }
        if (settings.hitboxes == 0) settings.hitboxes = HitboxHead;

        api.check("ragePreferHead", "Prefer head", settings.preferHead, nullptr, true, true, nullptr, false);
        float mp = float(settings.multipoint);
        if (SliderRow("##rageMulti", "Multi-point", mp, 1.f, 5.f, "%.0f", scale))
            settings.multipoint = int(mp + .5f);
        SliderRow("##rageMultiScale", "Point spread", settings.multipointScale, .1f, 1.f, "%.2f", scale);
        SliderRow("##rageMinDamage", "Min damage", settings.minDamage, 1.f, 150.f, "%.0f", scale);
        api.reveal("Min damage");
        SliderRow("##rageMinHitchance", "Min hitchance", settings.minHitchance, 0.f, 100.f, "%.0f%%", scale);
        api.reveal("Min hitchance");
        api.endCard();
    }

    if (api.beginCard("##rageShooting", "Shooting", 1, 0, 1)) {
        api.check("rageAutofire", "Auto fire", settings.autofire, nullptr, true, true, nullptr, false);
        api.check("rageAutoscope", "Auto scope", settings.autoscope, nullptr, true, true, nullptr, false);
        api.check("rageAutostop", "Auto stop", settings.autostop, nullptr, true, true, nullptr, false);
        SliderRow("##rageShotDelay", "Shot delay", settings.shotDelayMs, 0.f, 500.f, "%.0f ms", scale);
        SliderRow("##rageSpread", "Spread cone", settings.spreadDeg, 0.f, 5.f, "%.2f deg", scale);
        api.reveal("Spread cone");
        api.check("rageWallbang", "Wallbang", settings.wallbang, nullptr, true, true, nullptr, false);
        ImGui::BeginDisabled(!settings.wallbang);
        SliderRow("##rageWallScale", "Wall damage", settings.wallbangScale, .1f, 1.f, "%.2f", scale);
        ImGui::EndDisabled();
        ImGui::Separator();
#ifdef _WIN32
        ImGui::TextDisabled("%s", Status());
        ImGui::TextDisabled("%d targets  |  fov %.0f", TargetCount(), CurrentFov());
#else
        // Standalone preview does not load or execute the Windows runtime.
        ImGui::TextDisabled("UI preview only");
#endif
        api.endCard();
    }

    if (api.beginCard("##rageResolver", "Resolver", 1, 1, 1)) {
        api.check("rageResolver", "Enable resolver", settings.resolver, nullptr, true, true, nullptr, false);
        ImGui::BeginDisabled(!settings.resolver);
        const char* resolverModes[] = {"Estimate", "Brute force", "Hybrid"};
        ImGui::Combo("##rageResolverMode", &settings.resolverMode, resolverModes,
                     IM_ARRAYSIZE(resolverModes));
        ImGui::TextWrapped("Estimate reads the shoulder-bone yaw and compares it with the "
                           "networked eye angles. Hybrid falls back to the brute set after "
                           "two confirmed misses on the same player.");
        api.check("rageBacktrack", "Backtrack", settings.backtrack, nullptr, true, true, nullptr, false);
        ImGui::BeginDisabled(!settings.backtrack);
        SliderRow("##rageBacktrackMs", "Window", settings.backtrackMs, 0.f, 200.f, "%.0f ms", scale);
        ImGui::EndDisabled();
        ImGui::EndDisabled();
        api.endCard();
    }

    if (api.beginCard("##rageAntiAim", "Anti-aim", 0, 0, 1)) {
        api.check("rageAntiAim", "Enable anti-aim", settings.antiAim, nullptr, true, true, nullptr, false);
        ImGui::BeginDisabled(!settings.antiAim);
        const char* bases[] = {"Local view", "Back", "At targets", "Left", "Right", "Jitter"};
        ImGui::Combo("##rageYawBase", &settings.yawBase, bases, IM_ARRAYSIZE(bases));
        const char* pitches[] = {"None", "Down", "Up", "Zero", "Fake"};
        ImGui::Combo("##ragePitch", &settings.pitchMode, pitches, IM_ARRAYSIZE(pitches));
        SliderRow("##ragePitchValue", "Pitch", settings.pitchValue, -89.f, 89.f, "%.0f deg", scale);
        SliderRow("##rageYawOffset", "Yaw offset", settings.yawOffset, -180.f, 180.f, "%.0f deg", scale);
        SliderRow("##rageJitter", "Jitter", settings.jitterRange, 0.f, 180.f, "%.0f deg", scale);
        SliderRow("##rageDesync", "Desync limit", settings.desyncLimit, 0.f, 58.f, "%.0f deg", scale);
        api.check("rageAaFiring", "Active while firing", settings.aaActiveWhenFiring,
                  nullptr, true, true, nullptr, false);
        ImGui::EndDisabled();
        api.endCard();
    }
}

} // namespace rage
