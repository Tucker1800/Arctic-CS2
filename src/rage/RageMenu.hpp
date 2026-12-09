#pragma once
#include "src/rage/RageSettings.hpp"
#ifdef _WIN32
#include "src/rage/RageBot.hpp"
#endif
#include "src/menu/ArcticUiControls.hpp"
#include "src/menu/PanelLayouts.hpp"
#include <algorithm>
#include <cstdio>
#include <functional>
#include <string>

namespace rage {

struct PanelInfo {
    const char* id;
    int page, column;
    float rows;
};
inline constexpr PanelInfo Panels[] = {{"##rageAimAssist", 0, 0, 4}, {"##rageAimTuning", 0, 0, 4},
                                       {"##rageTargeting", 0, 1, 3}, {"##rageShooting", 0, 1, 7},
                                       {"##rageWeaponProfile", 0, 0, 5}, {"##rageAdvanced", 0, 1, 6},
                                       {"##rageAntiAim", 1, 0, 10},   {"##rageResolver", 1, 1, 4}};
inline panel_layouts::Columns DefaultPanels(int page = 0) {
    panel_layouts::Columns result;
    for (const auto& panel : Panels)
        if (panel.page == page)
            result[panel.column].push_back(panel.id);
    return result;
}
inline float PreferredHeight(const std::string& id, float rowHeight, float chrome) {
    for (const auto& panel : Panels)
        if (id == panel.id)
            return chrome + panel.rows * rowHeight;
    return chrome + rowHeight;
}

struct TabApi {
    float scale = 1.f;
    std::function<bool(const char*, const char*, int, int, int)> beginCard;
    std::function<void()> endCard;
    std::function<bool(const char*, const char*, bool&, void*, bool, bool, const char*, bool)> check;
    std::function<void(const char*)> reveal;
    std::function<void(const char*, const char*, const char* const*, int, int&)> select;
    std::function<const char*(ImGuiKey)> keyName;
};

inline bool SliderRow(const char* id, const char* label, float& value, float low, float high, const char* format,
                      float scale) {
    char text[32];
    std::snprintf(text, sizeof(text), format, value);
    return arctic_ui::ScalarRow(id, id, label, text, value, low, high, scale, ImGui::GetColorU32(ImGuiCol_Text));
}

inline ImVec2 ControlRow(const char* label) {
    const auto start = ImGui::GetCursorScreenPos();
    const float row = arctic_controls::Grid(arctic_controls::RowUnits());
    ImGui::SetCursorScreenPos({start.x, start.y + (row - ImGui::GetFontSize()) * .5f});
    ImGui::TextUnformatted(label);
    ImGui::SameLine();
    const float width = std::min(arctic_controls::Grid(ui::CTRL_W), ImGui::GetContentRegionAvail().x);
    ImGui::SetCursorScreenPos({ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x - width,
                               start.y + (row - arctic_ui::DropdownHeight()) * .5f});
    return start;
}
inline void EndControlRow(ImVec2 start) {
    ImGui::SetCursorScreenPos(start);
    ImGui::Dummy({0, std::max(0.f, arctic_controls::Grid(arctic_controls::RowUnits()) - ImGui::GetStyle().ItemSpacing.y)});
}

inline void RenderTab(const TabApi& api, int page = 0) {
    const float scale = api.scale;

    if (page == 0 && api.beginCard("##rageAimAssist", "Aim Assist", 0, 0, 2)) {
        ImGui::BeginDisabled(!SessionOverride());
        api.check("rageEnabled", "Enable Ragebot", settings.enabled, nullptr, true, true, nullptr, false);
        ImGui::EndDisabled();
        api.reveal("Enable Ragebot");
        ImGui::BeginDisabled(!settings.enabled);
        ImGui::BeginDisabled(!settings.enabled || !SessionOverride());

        const auto keyRow = ControlRow("Aim Key");
        if (arctic_ui::Button(api.keyName(static_cast<ImGuiKey>(settings.key)),
                              {ImGui::GetContentRegionAvail().x, arctic_ui::DropdownHeight()}))
            ImGui::OpenPopup("##rageKey");
        EndControlRow(keyRow);
        if (ImGui::BeginPopup("##rageKey")) {
            for (int key = ImGuiKey_NamedKey_BEGIN; key <= ImGuiKey_MouseX2; ++key) {
                if (key >= ImGuiKey_GamepadStart && key < ImGuiKey_MouseLeft)
                    continue;
                if (!ImGui::IsKeyPressed(static_cast<ImGuiKey>(key), false))
                    continue;
                settings.key = key;
                ImGui::CloseCurrentPopup();
                break;
            }
            ImGui::TextDisabled("Press any key, Esc cancels");
            if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }

        const char* modes[] = {"On Hold", "Toggle"};
        api.select("rageMode", "Aim Mode", modes, IM_ARRAYSIZE(modes), settings.mode);

        struct BoxRow {
            const char* label;
            std::uint32_t bit;
        };
        static constexpr BoxRow boxes[] = {{"Head", HitboxHead},
                                           {"Neck", HitboxNeck},
                                           {"Chest", HitboxChest},
                                           {"Stomach", HitboxStomach},
                                           {"Pelvis", HitboxPelvis}};
        std::string selected;
        for (const auto& row : boxes)
            if (settings.hitboxes & row.bit) {
                if (!selected.empty())
                    selected += ", ";
                selected += row.label;
            }
        const auto hitboxRow = ControlRow("Hitboxes");
        const auto at = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x, height = arctic_ui::DropdownHeight();
        const auto summary =
            ImGui::CalcTextSize(selected.c_str()).x > width - arctic_controls::Grid(ui::DOTS_W)
                ? std::to_string(std::count_if(std::begin(boxes), std::end(boxes),
                                               [](const auto& row) { return (settings.hitboxes & row.bit) != 0; })) +
                      " selected"
                : selected;
        if (arctic_ui::DropdownButton("##rageHitboxes", summary.c_str(), width, scale))
            ImGui::OpenPopup("##rageHitboxOptions");
        if (arctic_ui::BeginDropdownPopup("##rageHitboxOptions", at, width, height, scale)) {
            ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(.5f, .5f));
            for (const auto& row : boxes) {
                ImGui::BeginDisabled(settings.hitboxes == row.bit);
                if (ImGui::Selectable(row.label, (settings.hitboxes & row.bit) != 0,
                                      ImGuiSelectableFlags_NoAutoClosePopups, {0, 24 * scale}))
                    settings.hitboxes ^= row.bit;
                ImGui::EndDisabled();
            }
            ImGui::PopStyleVar();
            arctic_ui::EndDropdownPopup();
        }
        EndControlRow(hitboxRow);
        if (settings.hitboxes == 0)
            settings.hitboxes = HitboxHead;
        ImGui::EndDisabled();
        api.endCard();
    }

    if (page == 0 && api.beginCard("##rageTargeting", "Targeting", 1, 0, 2)) {
        ImGui::BeginDisabled(!settings.enabled || !SessionOverride());
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + arctic_controls::Grid((arctic_controls::RowUnits() - ui::TOGGLE_H) * .5f));
        SliderRow("##rageFov", "FOV", settings.fov, 1.f, 360.f, "%.0f deg", scale);
        api.reveal("FOV");
        SliderRow("##rageRange", "Max distance", settings.maxDistance, 5.f, 400.f, "%.0f m", scale);
        api.reveal("Max distance");

        api.check("ragePreferHead", "Prefer head", settings.preferHead, nullptr, true, true, nullptr, false);
        api.check("rageForceBodyAim", "Force body aim", settings.forceBodyAim, nullptr, true, true, nullptr, false);
        ImGui::EndDisabled();
        api.endCard();
    }

    if (page == 0 && api.beginCard("##rageAimTuning", "Aim Tuning", 0, 1, 2)) {
        ImGui::BeginDisabled(!settings.enabled || !SessionOverride());
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + arctic_controls::Grid((arctic_controls::RowUnits() - ui::TOGGLE_H) * .5f));
        float mp = float(settings.multipoint);
        if (SliderRow("##rageMulti", "Multi-point", mp, 1.f, 5.f, "%.0f", scale))
            settings.multipoint = int(mp + .5f);
        SliderRow("##rageMultiScale", "Point spread", settings.multipointScale, .1f, 1.f, "%.2f", scale);
        SliderRow("##rageMinDamage", "Min damage", settings.minDamage, 1.f, 150.f, "%.0f", scale);
        api.reveal("Min damage");
        SliderRow("##rageMinHitchance", "Min hitchance", settings.minHitchance, 0.f, 100.f, "%.0f%%", scale);
        api.reveal("Min hitchance");
        ImGui::TextDisabled("Falls back to the best score if nothing passes.");
        ImGui::EndDisabled();
        api.endCard();
    }

    if (page == 0 && api.beginCard("##rageShooting", "Automation", 1, 1, 2)) {
        ImGui::BeginDisabled(!settings.enabled || !SessionOverride());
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
        ImGui::EndDisabled();

        // Status and diagnostics stay live even while the bot is disabled,
        // so a "nothing works" report can be captured without arming it.
        ImGui::EndDisabled();
        ImGui::Separator();
#ifdef _WIN32
        ImGui::TextDisabled("%s", Status());
        ImGui::TextDisabled("%d targets  |  yaw %.0f", TargetCount(), CurrentYaw());
        if (arctic_ui::Button("Write diagnostic", {-1, arctic_ui::DropdownHeight()}))
            Diagnose();
        ImGui::TextDisabled("rage-diag.txt");
#else
        ImGui::TextDisabled("UI preview only");
#endif
        ImGui::BeginDisabled(!settings.enabled);
        api.endCard();
    }

    // These controls are deliberately UI-only. They provide a layout preview
    // for additional rage settings without changing the runtime settings or
    // being serialized into user configs.
    if (page == 0 && api.beginCard("##rageWeaponProfile", "Weapon Profile", 0, 2, 2)) {
        static int previewWeaponGroup = 0;
        static bool previewPerWeapon = false;
        static float previewDamage = 30.f;
        static float previewHitchance = 55.f;
        static float previewPointScale = .55f;
        const char* weaponGroups[] = {"Global", "Rifles", "AWP / Scout", "Pistols", "Heavy"};
        api.select("ragePreviewWeaponGroup", "Weapon group", weaponGroups, IM_ARRAYSIZE(weaponGroups),
                   previewWeaponGroup);
        api.check("ragePreviewPerWeapon", "Override global settings", previewPerWeapon, nullptr, true, true,
                  nullptr, false);
        ImGui::BeginDisabled(!previewPerWeapon);
        SliderRow("##ragePreviewDamage", "Min damage", previewDamage, 1.f, 150.f, "%.0f", scale);
        SliderRow("##ragePreviewHitchance", "Hitchance", previewHitchance, 0.f, 100.f, "%.0f%%", scale);
        SliderRow("##ragePreviewPointScale", "Point scale", previewPointScale, .1f, 1.f, "%.2f", scale);
        ImGui::EndDisabled();
        ImGui::TextDisabled("Preview only — not connected to gameplay.");
        api.endCard();
    }

    if (page == 0 && api.beginCard("##rageAdvanced", "Advanced", 1, 2, 2)) {
        static bool previewSafePoint = false;
        static bool previewDoubleTap = false;
        static bool previewDamageOverride = false;
        static bool previewAutoPeek = false;
        static float previewOverrideDamage = 50.f;
        static int previewStopMode = 1;
        api.check("ragePreviewSafePoint", "Safe point", previewSafePoint, nullptr, true, true, nullptr, false);
        api.check("ragePreviewDoubleTap", "Double tap", previewDoubleTap, nullptr, true, true, nullptr, false);
        api.check("ragePreviewDamageOverride", "Damage override", previewDamageOverride, nullptr, true, true,
                  nullptr, false);
        ImGui::BeginDisabled(!previewDamageOverride);
        SliderRow("##ragePreviewOverrideDamage", "Override damage", previewOverrideDamage, 1.f, 150.f, "%.0f",
                  scale);
        ImGui::EndDisabled();
        api.check("ragePreviewAutoPeek", "Auto peek", previewAutoPeek, nullptr, true, true, nullptr, false);
        const char* stopModes[] = {"Early", "Ideal", "Full"};
        api.select("ragePreviewStopMode", "Auto-stop mode", stopModes, IM_ARRAYSIZE(stopModes), previewStopMode);
        ImGui::TextDisabled("Preview only — not connected to gameplay.");
        api.endCard();
    }

    if (page == 1 && api.beginCard("##rageResolver", "Resolver", 1, 0, 1)) {
        ImGui::BeginDisabled(!SessionOverride());
        api.check("rageResolver", "Enable Resolver", settings.resolver, nullptr, true, true, nullptr, false);
        ImGui::EndDisabled();
        ImGui::BeginDisabled(!settings.resolver || !SessionOverride());
        const char* resolverModes[] = {"Estimate", "Brute force", "Hybrid"};
        api.select("rageResolverMode", "Mode", resolverModes, IM_ARRAYSIZE(resolverModes), settings.resolverMode);
        api.check("rageBacktrack", "Backtrack", settings.backtrack, nullptr, true, true, nullptr, false);
        ImGui::BeginDisabled(!settings.backtrack);
        SliderRow("##rageBacktrackMs", "Window", settings.backtrackMs, 0.f, 200.f, "%.0f ms", scale);
        ImGui::EndDisabled();
        ImGui::EndDisabled();
        api.endCard();
    }

    if (page == 1 && api.beginCard("##rageAntiAim", "Anti-Aim", 0, 0, 1)) {
        ImGui::BeginDisabled(!SessionOverride());
        api.check("rageAntiAim", "Enable Anti-Aim", settings.antiAim, nullptr, true, true, nullptr, false);
        ImGui::EndDisabled();
        ImGui::BeginDisabled(!settings.antiAim || !SessionOverride());
        const char* pitches[] = {"None", "Down", "Up", "Zero", "Fake"};
        api.select("ragePitch", "Pitch", pitches, IM_ARRAYSIZE(pitches), settings.pitchMode);
        const char* bases[] = {"Local view", "Back", "At targets", "Left", "Right", "Jitter"};
        api.select("rageYawBase", "Yaw", bases, IM_ARRAYSIZE(bases), settings.yawBase);
        SliderRow("##rageYawOffset", "Yaw offset", settings.yawOffset, -180.f, 180.f, "%.0f deg", scale);
        SliderRow("##ragePitchValue", "Pitch", settings.pitchValue, -89.f, 89.f, "%.0f deg", scale);
        SliderRow("##rageJitter", "Jitter", settings.jitterRange, 0.f, 180.f, "%.0f deg", scale);
        SliderRow("##rageDesync", "Desync limit", settings.desyncLimit, 0.f, 58.f, "%.0f deg", scale);
        api.check("rageAaFiring", "Active while firing", settings.aaActiveWhenFiring, nullptr, true, true, nullptr,
                  false);
        ImGui::EndDisabled();
        api.check("rageNoRecoil", "No recoil", settings.noRecoil, nullptr, true, true, nullptr,
                  false);
        api.endCard();
        ImGui::EndDisabled();
    }
}

} // namespace rage
