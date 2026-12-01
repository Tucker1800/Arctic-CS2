#pragma once
struct ImFont;
#include "imgui.h"
#include "src/menu/EspLayout.hpp"
#include <string>
#include "src/aim/AimCore.hpp"
#include "src/visuals/esp/SoundEsp.hpp"

namespace base_ui {
struct LiveAimSettings {
    bool enabled = false;
    ImGuiKey key = ImGuiKey_MouseRight;
    int mode = 0, hitboxes = 1;
    float smoothness = 5.f, fov = 120.f;
    int reactionDelay = 0;
    bool players = false, enemiesOnly = false, team = false;
    bool recoilControl = false;
    bool targetLock = false;
    float humanisation = 55.f, recoilX = 100.f, recoilY = 100.f;
    bool recoilVisual = false;
    ImU32 recoilVisualColour = IM_COL32(255, 202, 90, 255);
    float overshoot, whiff, tremor, settle, deadzone, pitchLooseness, maxTurnSpeed, reactionJitter;
    int hitboxPriority = 0;
    float targetSwitchMargin = 1.5f;
    bool showFovCircle = false;
    float leadScale = 75.f;
    float latency = 18.f;
};
LiveAimSettings GetLiveAimSettings();
void SetAimWeaponCategory(const char* weapon);
bool HasAimConfigurations();
int AimConfigurationSource();
struct LiveTriggerSettings {
    bool enabled;
    ImGuiKey key;
    int mode;
    float delay;
    bool headOnly;
    float hitchance;
    bool humanised = false;
    float humanReaction = 120.f;
    float humanWhiff = 6.f;
    bool wallbang = true;
    float wallThickness = 25.f;
};
LiveTriggerSettings GetLiveTriggerSettings();
struct LiveMiscSettings {
    bool preventAfk = false, hitSound = false, logHits = false, logDamage = false;
    bool bunnyHop = false;
    bool fovEnabled = false, thirdPerson = false;
    float cameraFov = 90.f;
    std::string hitSoundFile = "hit.wav";
    float hitSoundVolume = 100.f;
    bool autoAccept = false;
    bool airStrafe = false;
    int crosshair = 0;
    bool speedCounter = false, speedGraph = false;
    bool browserRadar = false;
    bool preserveKillfeed = false, dynamicLight = false;
    float crosshairSize = 5.f, crosshairThickness = 1.5f;
    bool unlockLoadout = false;
    ImU32 crosshairColour = IM_COL32_WHITE;
};
LiveMiscSettings GetLiveMiscSettings();
bool GrenadePredictionEnabled();
struct LiveGrenadeStyle {
    float thickness = 1.5f;
    bool bounces = true, endpoint = true, flightTime = true, glow = false;
};
LiveGrenadeStyle GetLiveGrenadeStyle();
sound_esp::Settings GetLiveSoundSettings();
// Live ESP and Chams settings: used to update the preview in real time as the user adjusts the settings in the menu.
// The GetLiveEspSettings() and GetLiveChamsSettings() functions return the current settings, which are used to render
// the preview.
struct LiveEspSettings {
    bool enabled, box2d, name, health, teamCheck, box3d;
    unsigned int boxColour, nameColour, healthColour;
    bool snapLines = false, distanceLabel = false;
    float maxDistance = 0.f;
    unsigned int snapColour = 0, distanceColour = 0;
    bool droppedWeapons = false;
    unsigned int weaponWorldColour = 0;
    bool playerWeapon = false, defuseKit = false, chickens = false, hostages = false, droppedBomb = false;
    unsigned int playerWeaponColour = 0, kitColour = 0, chickenColour = 0, hostageColour = 0, bombColour = 0;
    bool radar = false;
    unsigned int radarColour = 0;
    bool experimentalTint = false;
    unsigned int tintColour = 0;
    bool skeleton = false;
    unsigned skeletonColour = 0;
    bool boxFill = false;
    unsigned boxFillColour = 0;
    bool playerStatus = false;
    ImU32 playerStatusColour = IM_COL32_WHITE;
    ImU32 armorColour = IM_COL32(51, 140, 255, 255);
    bool armorBar = false;
    int boxStyle = 0, barStyle = 0, snapStyle = 0;
    bool barValues = false;
    bool headCircle = false;
    ImU32 headCircleColour = IM_COL32_WHITE;
    float headCircleSize = 1.f;
    esp_layout::Layout layout{};
    unsigned int nameBackground = 0;
    unsigned int weaponBackground = 0;
    unsigned int distanceBackground = 0;
    unsigned int kitBackground = 0;
    unsigned int droppedWeaponBackground = 0;
    unsigned int bombBackground = 0;
    int snapOrigin = 0;
    float boxThickness = 1.f;
    bool healthBoxColour = false, boxGlow = false, skeletonJoints = false;
    float boxGlowStrength = .45f;
    bool offscreenArrows = false, offscreenDistance = false;
    float offscreenArrowSize = 13.f;
    ImU32 offscreenColour = IM_COL32(255, 0, 102, 255);
    float skeletonThickness = 1.4f;
    bool viewDirection = false, ammoCount = false;
    float viewDirectionLength = 50.f;
    ImU32 viewDirectionColour = IM_COL32_WHITE;
    bool statusScoped = true, statusDefusing = true, statusReloading = true, statusFlashed = true;
    ImU32 jointsColour = IM_COL32(245,245,245,255), nameAccent = IM_COL32(255,0,102,255), badgeAccent = IM_COL32(255,0,102,255);
    int armorBarStyle = 3;
    bool armorBarValues = true;
};

LiveEspSettings GetLiveEspSettings();
bool SpectatorListEnabled();
bool WeaponScoreboardEnabled();
struct LiveChamsSettings {
    int style = 0; // Stable profile ID
    bool visible = true, behindWalls = false;
    unsigned visibleColour = 0, hiddenColour = 0;
    unsigned visibleGlowColour = 0, hiddenGlowColour = 0;
};

LiveChamsSettings GetLiveChamsSettings();

// Non-owning ImGui texture IDs. Supply 36 loaded 512x768 PNG frames, angles 0..350.
// Pass nullptr, 0 before releasing textures or on device reset.
void SetCharacterRotationFrames(const ImTextureID* frames, int count);

void Configure();

void Reset();

void SetTitle(const char* title, const char* subtitle);

void SetTitleFont(ImFont* font);

void Render(bool* visible, bool* stopRequested);
} // namespace base_ui
