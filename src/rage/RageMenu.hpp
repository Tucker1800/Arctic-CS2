#pragma once
#include "src/rage/RageBot.hpp"
#include "src/menu/ArcticUiControls.hpp"
#include <cstdio>
#include <functional>
#include <string>

namespace rage {
namespace {

struct TabApi {
    float scale = 1.f;
    std::function<bool(const char*, const char*, int, int, int)> beginCard;
    std::function<void()> endCard;
    std::function<bool(const char*, const char*, bool&, void*, bool, bool, const char*, bool)> check;
    std::function<void(const char*)> reveal;
};

inline void FloatRow(const char* id, const char* label, float& value,
                     float low, float high, const char* format) {
    char text[32];
    std::snprintf(text, sizeof(text), format, value);
    arctic_ui::ScalarRow(id, id, label, text, value, low, high,
                         arctic_controls::scale,
                         ImGui::GetColorU32(ImGuiCol_Text));
}

inline bool KeyCapture(int& key) {
    for (int candidate = ImGuiKey_NamedKey_BEGIN; candidate <= ImGuiKey_MouseX2; ++candidate) {
        if (candidate >= ImGuiKey_GamepadStart && candidate < ImGuiKey_MouseLeft) continue;
        if (!ImGui::IsKeyPressed(static_cast<ImGuiKey>(candidate), false)) continue;
        key = candidate;
        return true;
    }
    return false;
}

} // namespace

inline void RenderTab(const TabApi& api) {
    bool allowed = SessionOverride();
    if (!allowed) settings.enabled = false;
    if (api.beginCard("##rageTargeting", "Targeting", 0, 0, 1)) {
        ImGui::TextColored(ImVec4(1.f, .30f, .30f, 1.f),
                           "%s", allowed ? "Manual override active" : "Rage locked");
        ImGui::TextWrapped("%s", allowed
            ? "Server type is unverified. Lock Rage before joining public matchmaking."
            : "Server type cannot be verified. Rage is disabled by default.");
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.58f, .07f, .10f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.76f, .10f, .14f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(.90f, .12f, .16f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.f, 1.f, 1.f, 1.f));
        if (arctic_ui::Button(allowed ? "Lock Rage" : "Override restriction",
                              ImVec2(-1, arctic_ui::DropdownHeight()))) {
            settings.enabled = false;
            allowed = !allowed;
            SetSessionOverride(allowed);
        }
        ImGui::PopStyleColor(4);
        ImGui::Separator();
        ImGui::BeginDisabled(!allowed);
        api.check("rageEnabled", "Enable Ragebot", settings.enabled, nullptr, true, true, nullptr, false);
        api.reveal("Enable Ragebot");

        ImGui::TextUnformatted("Rage key");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1);
        const std::string keyLabel = "Bind: " + std::string(ImGui::GetKeyName((ImGuiKey)settings.key));
        if (ImGui::Button(keyLabel.c_str(), ImVec2(-1, arctic_ui::DropdownHeight())))
            ImGui::OpenPopup("##rageKeyPopup");
        if (ImGui::BeginPopup("##rageKeyPopup")) {
            if (KeyCapture(settings.key)) ImGui::CloseCurrentPopup();
            ImGui::TextDisabled("Press a key. Esc cancels.");
            if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }

        const char* modes[] = {"On hold", "Toggle"};
        ImGui::SetNextItemWidth(-1);
        ImGui::Combo("##rageMode", &settings.mode, modes, IM_ARRAYSIZE(modes));

        FloatRow("##rageFov", "FOV", settings.fov, 1.f, 360.f, "%.0f deg");
        api.reveal("FOV");
        FloatRow("##rageRange", "Max distance", settings.maxDistance, 5.f, 400.f, "%.0f m");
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
        ImGui::SetNextItemWidth(-1);
        ImGui::SliderInt("##rageMulti", &settings.multipoint, 1, 5, "Multi-point %d");
        FloatRow("##rageMultiScale", "Point spread", settings.multipointScale, .1f, 1.f, "%.2f");
        FloatRow("##rageMinDamage", "Min damage", settings.minDamage, 1.f, 150.f, "%.0f");
        api.reveal("Min damage");
        FloatRow("##rageMinHitchance", "Min hitchance", settings.minHitchance, 0.f, 100.f, "%.0f%%");
        api.reveal("Min hitchance");
        ImGui::EndDisabled();
        api.endCard();
    }

    if (api.beginCard("##rageShooting", "Shooting", 1, 0, 1)) {
        ImGui::BeginDisabled(!allowed);
        api.check("rageAutofire", "Auto fire", settings.autofire, nullptr, true, true, nullptr, false);
        api.check("rageAutoscope", "Auto scope", settings.autoscope, nullptr, true, true, nullptr, false);
        api.check("rageAutostop", "Auto stop", settings.autostop, nullptr, true, true, nullptr, false);
        FloatRow("##rageShotDelay", "Shot delay", settings.shotDelayMs, 0.f, 500.f, "%.0f ms");
        FloatRow("##rageSpread", "Spread cone", settings.spreadDeg, 0.f, 5.f, "%.2f deg");
        api.reveal("Spread cone");
        api.check("rageWallbang", "Wallbang", settings.wallbang, nullptr, true, true, nullptr, false);
        ImGui::BeginDisabled(!settings.wallbang);
        FloatRow("##rageWallScale", "Wall damage", settings.wallbangScale, .1f, 1.f, "%.2f");
        ImGui::EndDisabled();
        ImGui::Separator();
        ImGui::TextDisabled("%s", Status());
        ImGui::TextDisabled("%d targets  |  yaw %.0f", TargetCount(), CurrentYaw());
        ImGui::EndDisabled();
        api.endCard();
    }

    if (api.beginCard("##rageResolver", "Resolver", 1, 1, 2)) {
        ImGui::BeginDisabled(!allowed);
        api.check("rageResolver", "Enable resolver", settings.resolver, nullptr, true, true, nullptr, false);
        ImGui::BeginDisabled(!settings.resolver);
        const char* resolverModes[] = {"Estimate", "Brute force", "Hybrid"};
        ImGui::SetNextItemWidth(-1);
        ImGui::Combo("##rageResolverMode", &settings.resolverMode, resolverModes, IM_ARRAYSIZE(resolverModes));
        ImGui::TextWrapped("Estimate compares the shoulder-bone yaw against the networked eye "
                           "angles. Hybrid rotates the brute set after two confirmed misses.");
        api.check("rageBacktrack", "Backtrack", settings.backtrack, nullptr, true, true, nullptr, false);
        ImGui::BeginDisabled(!settings.backtrack);
        FloatRow("##rageBacktrackMs", "Window", settings.backtrackMs, 0.f, 200.f, "%.0f ms");
        ImGui::EndDisabled();
        ImGui::EndDisabled();
        ImGui::EndDisabled();
        api.endCard();
    }

    if (api.beginCard("##rageAntiAim", "Anti-aim", 0, 1, 2)) {
        ImGui::BeginDisabled(!allowed);
        api.check("rageAntiAim", "Enable anti-aim", settings.antiAim, nullptr, true, true, nullptr, false);
        ImGui::BeginDisabled(!settings.antiAim);
        const char* bases[] = {"Local view", "Back", "At targets", "Left", "Right", "Jitter"};
        ImGui::SetNextItemWidth(-1);
        ImGui::Combo("##rageYawBase", &settings.yawBase, bases, IM_ARRAYSIZE(bases));
        const char* pitches[] = {"None", "Down", "Up", "Zero", "Fake"};
        ImGui::SetNextItemWidth(-1);
        ImGui::Combo("##ragePitch", &settings.pitchMode, pitches, IM_ARRAYSIZE(pitches));
        FloatRow("##ragePitchValue", "Pitch", settings.pitchValue, -89.f, 89.f, "%.0f deg");
        FloatRow("##rageYawOffset", "Yaw offset", settings.yawOffset, -180.f, 180.f, "%.0f deg");
        FloatRow("##rageJitter", "Jitter", settings.jitterRange, 0.f, 180.f, "%.0f deg");
        FloatRow("##rageDesync", "Desync limit", settings.desyncLimit, 0.f, 58.f, "%.0f deg");
        api.check("rageAaFiring", "Active while firing", settings.aaActiveWhenFiring,
                  nullptr, true, true, nullptr, false);
        ImGui::EndDisabled();
        ImGui::EndDisabled();
        api.endCard();
    }
}

} // namespace rage