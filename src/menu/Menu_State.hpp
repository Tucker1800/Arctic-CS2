#pragma once
#include "imgui.h"
#include "src/menu/EspLayout.hpp"
#include <string>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include "src/aim/AimCore.hpp"
#include "src/aim/AimProfiles.hpp"

namespace arctic_menu {
// Seven stable page IDs; the sidebar defines their display order.
inline int activeTab = 0;
inline int activeProfile = 0;
inline bool profileSaved = false;
inline std::string menuTitle = "CS2";
inline std::string menuSubtitle = "EXTERNAL";
inline ImFont* gTitleFont = nullptr;

// Tab IDs 0..5 remain stable; Player List is ID 6.
inline const char* tabs[7] = {"Aimbot", "Visuals", "Skin Studio", "Utilities", "Settings", "World", "Player List"};

// Boolean flags
inline bool espEnabled = false;
inline bool nativeRadarEnabled = false;
inline bool espLeft[4] = {false, false, false, false};
inline bool espRight[4] = {false, false, false, false};
inline bool espExtras[5] = {false, false, false, false, false};
inline bool espDetails[5] = {false, false, false, false, false};
inline float espRange = 50.f;
inline int espBoxStyle = 0, espBarStyle = 3, espSnapStyle = 0;
inline int espSnapOrigin = 0; // Bottom, centre, top.
inline float espBoxThickness = 1.f;
inline bool espHealthBoxColour = false, espBoxGlow = false, espSkeletonJoints = false;
inline float espBoxGlowStrength = .45f;
inline bool espOffscreenArrows = false, espOffscreenDistance = false;
inline float espOffscreenArrowSize = 13.f;
inline bool espBarValues = true;
inline int espArmorBarStyle = 3;
inline bool espArmorBarValues = true;
inline bool soundEspEnabled = false, soundEspEnemies = false, soundEspFriendly = false,
            soundEspTeammatesEnemies = false;
inline ImVec4 soundEspEnemyColour{1.f, 55.f / 255.f, 55.f / 255.f, 100.f / 255.f};
inline ImVec4 soundEspFriendlyColour{55.f / 255.f, 155.f / 255.f, 1.f, 100.f / 255.f};
// Visual environment effect, disabled by default. Lower exposure is darker.
inline bool nightModeEnabled = false;
inline float nightExposure = 0.18f;
// Skybox replacement, disabled by default. Preset indexes the colour table in Sky.cpp.
inline bool skyboxEnabled = false;
inline int skyboxTintPreset = 0;
inline float skyboxTintStrength = 1.f;
inline int chamsMode = 0;       // Stable profile ID
inline int weaponLabelMode = 0; // 0 = Off, 1 = Text, 2 = Icons.
inline bool chamsInView = false;
inline bool chamsBehindWalls = false;
inline ImVec4 chamsVisibleGlow = ImVec4(.25f, .85f, 1.f, 1.f), chamsHiddenGlow = ImVec4(.25f, .85f, 1.f, 1.f);
inline ImVec4 chamsVisible = ImVec4(.22f, .65f, 1.f, 1.f);
inline ImVec4 chamsOccluded = ImVec4(.75f, .32f, 1.f, 1.f);
// Persistent controls consumed by the guarded basic aiming runtime.
using aim_profiles::AimSettings;
using aim_profiles::TriggerSettings;
inline aim_profiles::Store aimProfiles;
inline AimSettings& aimSettings = aimProfiles.global.aim;
inline TriggerSettings& triggerSettings = aimProfiles.global.trigger;
inline aim_profiles::Category activeAimCategory = aim_profiles::Category::Unknown;
inline int aimConfigScope = 0, aimConfigCategory = 0;
inline bool capturingTriggerKey = false;
inline int triggerCaptureFrame = 0;
inline bool capturingAimKey = false;
inline int aimCaptureFrame = 0;

inline const char* AimKeyName(ImGuiKey key) {
    switch (key) {
    case ImGuiKey_MouseLeft:
        return "Mouse 1";
    case ImGuiKey_MouseRight:
        return "Mouse 2";
    case ImGuiKey_MouseMiddle:
        return "Mouse 3";
    case ImGuiKey_MouseX1:
        return "Mouse 4";
    case ImGuiKey_MouseX2:
        return "Mouse 5";
    default:
        return ImGui::GetKeyName(key);
    }
}

// Humanisation state. `inline` so every TU shares one instance.
inline aim_core::Humanizer gHumaniser;
inline aim_core::RecoilState gRecoil;
inline std::uint64_t gLastTarget = 0;

// Menu units -> runtime units. Clamped so a hand-edited config cannot
// produce a deadzone of zero or a turn speed the integrator cannot use.
inline aim_core::HumanParams ToHumanParams(const AimSettings& a) {
    aim_core::HumanParams p;
    p.strength = std::clamp(a.humanisation, 0.f, 100.f);
    p.overshoot = std::clamp(a.overshoot, 0.f, 60.f) * .01f;
    p.whiff = std::clamp(a.whiff, 0.f, 60.f) * .01f;
    p.tremor = std::clamp(a.tremor, 0.f, 1.5f);
    p.settle = std::clamp(a.settle, 0.f, 100.f) * .01f;
    p.deadzone = std::max(.02f, std::clamp(a.deadzone, 2.f, 100.f) * .01f);
    p.pitchScale = 1.f - std::clamp(a.pitchLooseness, 0.f, 60.f) * .01f;
    p.maxSpeed = std::clamp(a.maxTurnSpeed, 100.f, 2000.f);
    p.reactionMs = float(std::clamp(a.reactionDelay, 0, 500));
    p.reactionSpread = std::clamp(a.reactionJitter, 0.f, 100.f) * .01f;
    return p;
}

// Call once per frame with the resolved identity, before StepAim.
// Returns false when nothing is locked.
inline bool SyncAimTarget(std::uint64_t id, aim_core::Angles cur, const AimSettings& a) {
    if (id != gLastTarget) {
        gLastTarget = id;
        if (id)
            gHumaniser.Acquire(cur, ToHumanParams(a));
        else
            gHumaniser.Release();
    }
    return id != 0;
}

// Recoil is folded into the goal before smoothing, so the humaniser never
// smooths the punch and the aim separately.
inline aim_core::Angles StepAim(aim_core::Angles cur, aim_core::Angles goal, aim_core::Angles punch, float dt,
                                const AimSettings& a) {
    gRecoil.Update(punch, dt, a.recoilControl ? 200.f : 0.f);
    return gHumaniser.Update(cur, gRecoil.Apply(goal), dt, ToHumanParams(a));
}

// Gate closed, target died, weapon changed, menu reset.
inline void ResetAimState() {
    gHumaniser.Release();
    gRecoil.Reset();
    gLastTarget = 0;
}

inline const char* miscMovementLabels[] = {"Bunny Hop", "Air Strafe"};

// Index 0 and 1 are reserved for compatibility with old numeric feature IDs.
inline const char* miscFeatureLabels[] = {"",
                                          "",
                                          "Prevent AFK Kick",
                                          "Unlock Loadout",
                                          "Hit Sound",
                                          "Automatic Purchase",
                                          "Automatic Grenade Release",
                                          "Auto-Accept Matchmaking"};
inline const char* miscLogLabels[] = {"Hits", "Misses", "Damage", "Purchases", "Round Events"};

inline bool miscMovement[2]{}, miscFeatures[8]{}, miscLogEvents[5]{};
inline bool miscUntrustedMode = false;
inline bool settingsLeft[4] = {};
inline bool settingsRight[4] = {false, false, false, false};

// Color palette for ESP and Chams.
struct EspPalette {
    ImVec4 joints{245.f/255.f,245.f/255.f,245.f/255.f,1.f};
    ImVec4 nameAccent{1.f,0.f,.4f,1.f};
    ImVec4 badgeAccent{1.f,0.f,.4f,1.f};
    ImVec4 nameBackground{0.f, 0.f, 0.f, 0.f};
    ImVec4 weaponBackground{18.f / 255, 18.f / 255, 21.f / 255, 225.f / 255};
    ImVec4 distanceBackground{18.f / 255, 18.f / 255, 21.f / 255, 225.f / 255};
    ImVec4 kitBackground{18.f / 255, 18.f / 255, 21.f / 255, 225.f / 255};
    ImVec4 droppedWeaponBackground{0.f, 0.f, 0.f, 0.f};
    ImVec4 bombBackground{0.f, 0.f, 0.f, 0.f};
    ImVec4 box = ImVec4(1.f, 0.f, .4f, 1.f);
    ImVec4 name = ImVec4(245.f/255.f, 245.f/255.f, 245.f/255.f, 1.f);
    ImVec4 health = ImVec4(1.f, 0.f, .4f, 1.f);
    ImVec4 box3d = ImVec4(217.f/255.f, 0.f, 87.f/255.f, 1.f);
    ImVec4 skeleton = ImVec4(1.f, 0.f, .4f, 1.f);
    ImVec4 distance = ImVec4(245.f/255.f, 245.f/255.f, 245.f/255.f, 1.f);
    ImVec4 team = ImVec4(255.f/255.f, 128.f/255.f, 179.f/255.f, 1.f);
    ImVec4 snap = ImVec4(.8f, 0.f, 82.f/255.f, 1.f);
    ImVec4 offscreen = ImVec4(1.f, 0.f, .4f, 1.f);
    ImVec4 weapon = ImVec4(1.f, 1.f, 1.f, 1.f);
    ImVec4 world[4] = {ImVec4(1.f, 1.f, 1.f, 1.f), ImVec4(.8f, .3f, 1.f, 1.f), ImVec4(.95f, .45f, .85f, 1.f),
                       ImVec4(1.f, .85f, .25f, 1.f)};
    ImVec4 details[5] = {ImVec4(1.f, .25f, .45f, 1.f), ImVec4(1.f, .94f, .35f, 1.f), ImVec4(.3f, 1.f, .65f, 1.f),
                         ImVec4(1.f, 1.f, 1.f, 1.f), ImVec4(.65f, .7f, 1.f, 1.f)};
};

inline EspPalette espPalette;
inline bool espBoxFill = false;
inline bool espExperimentalTint = false;
inline bool espPlayerStatus = false, espArmorBar = false;
inline esp_layout::Layout espLayout{};
inline bool espHeadCircle = false;
inline float grenadePathThickness = 1.5f;
inline bool grenadeBounceMarkers = true, grenadeEndpoint = true, grenadeFlightTime = true, grenadePathGlow = false;
inline float espHeadCircleSize = 1.f;
inline float espSkeletonThickness = 1.4f;
inline bool espViewDirection = false, espAmmoCount = false;
inline float espViewDirectionLength = 50.f;
inline ImVec4 espViewDirectionColour{1.f, 1.f, 1.f, 1.f};
inline bool espStatusScoped = true, espStatusDefusing = true, espStatusReloading = true, espStatusFlashed = true;
inline ImVec4 espHeadCircleColour{1.f, 1.f, 1.f, 1.f};
inline bool miscShowWatermark = true;
inline bool miscWeaponScoreboard = false;
inline bool miscBrowserRadar = false;
inline bool miscPreserveKillfeed = false, miscDynamicLight = false;
inline bool miscSpeedCounter = false, miscSpeedGraph = false;
inline float spectatorHudX = 1.f, spectatorHudY = 0.f;
inline float miscSpeedHudX = 1.f, miscSpeedHudY = 0.f; // Top-right, inset like watermark.
inline int miscCrosshair = 0;
inline ImVec4 miscCrosshairColour{1.f, 1.f, 1.f, 1.f};
inline float miscCrosshairSize = 5.f, miscCrosshairThickness = 1.5f;
inline ImVec4 espArmorColour{.8f, 0.f, 82.f/255.f, 1.f};
inline ImVec4 espPlayerStatusColour{1, 1, 1, 1};
inline bool miscShowFps = false, miscShowClock = false, miscFovEnabled = false, miscThirdPerson = false, miscUnlockLoadout = false;
inline float miscCameraFov = 90.f;
// Published by the game worker; read by the menu without crossing render state.
inline std::atomic<const char*> miscCameraStatus{"Camera: off"};
inline constexpr std::size_t namePreviewTextCapacity = 65;
inline std::string miscPreviewName;
inline std::string miscPreviewTag;
inline bool miscAnimatePreviewTag = false;
inline std::string miscHitSoundFile = "hit.wav";
inline float miscHitSoundVolume = 100.f;
inline ImVec4 espBoxFillColour{0, 0, 0, 0.5f};
inline ImVec4 espTintColour{1, 1, 1, 1};

} // namespace arctic_menu
