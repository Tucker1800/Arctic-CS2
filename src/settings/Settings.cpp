#include "src/settings/Environment.hpp"
#include "src/visuals/chams/ChamsMaterials.hpp"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#endif
#include "Settings.hpp"
#include "src/rage/RageSettings.hpp"
#include "src/aim/AimProfilesJson.hpp"
#include "src/misc/HitSounds.hpp"
#include "../menu/Menu_State.hpp"
#include "../menu/MenuTheme.hpp"
#include "../menu/PanelLayouts.hpp"
#include <set>
#include "../menu/ColourPicker.hpp"
#include "../menu/ArcticUiControls.hpp"
#include "../menu/Skin_Changer.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <type_traits>

#include <cctype>

// Read-only feature reference. It never modifies a feature or profile.
namespace {
void DrawFeatureLibrary(float scale, float width) {
    struct Entry { const char* category; const char* name; const char* description; };
    static constexpr Entry entries[] = {
        {"Ragebot", "OVERRIDE SAFTETY-NET", "Unlocks the Rage page controls for the current session. Avoid Official Match Making servers."},
        {"Ragebot", "Enable Ragebot", "Enables Ragebot. Its controls require both this toggle and the safety-net override."},
        {"Ragebot", "Aim key / mode", "Choose the activation key and whether it uses hold or toggle."},
        {"Ragebot", "Hitboxes", "Choose eligible head, neck, chest, stomach and pelvis hitboxes."},
        {"Ragebot", "FOV / max distance", "Limits eligible targets by angle and distance."},
        {"Ragebot", "Prefer head", "Gives head aim points a higher targeting score."},
        {"Ragebot", "Force body aim", "Excludes head and neck. Uses selected body hitboxes, or chest, stomach and pelvis when none are selected."},
        {"Ragebot", "Multi-point / point spread", "Controls the number and spacing of aim points sampled around hitboxes."},
        {"Ragebot", "Min damage / min hitchance", "Sets the minimum damage and estimated hit chance for a shot."},
        {"Ragebot", "Auto fire / auto scope / auto stop", "Controls automatic firing, scoping and stopping."},
        {"Ragebot", "Shot delay / spread cone", "Sets firing delay and the spread estimate used by targeting."},
        {"Ragebot", "Wallbang / wall damage", "Enables penetration checks and adjusts the wall-damage estimate."},
        {"Ragebot", "Enable Anti-Aim", "Unlocks Anti-Aim controls independently when the safety-net override is enabled."},
        {"Ragebot", "Pitch / yaw / yaw offset", "Chooses the pitch and yaw modes and adjusts their angles."},
        {"Ragebot", "Jitter / desync limit", "Controls yaw variation and the configured desync limit."},
        {"Ragebot", "Active while firing", "Allows Anti-Aim to remain active while firing."},
        {"Ragebot", "Enable Resolver / mode", "Unlocks Resolver controls independently with the safety-net override. Choose Estimate, Brute force or Hybrid."},
        {"Ragebot", "Backtrack / window", "Enables historical target positions and sets their maximum age."},
        {"Targeting", "Global Override / weapon categories", "Unlocks separate Legit profiles for Rifles, SMGs, Pistols, Snipers, Shotguns and LMGs. With it off, all weapons inherit Global."},
        {"Targeting", "Enable Aimbot", "Automatically assists with aiming at a selected target."},
        {"Targeting", "Aim key / mode", "Choose the input and whether activation uses hold or toggle."},
        {"Targeting", "Hitboxes / priority", "Choose which body areas are eligible for targeting."},
        {"Targeting", "Target lock", "Keeps the current target selected while it remains eligible."},
        {"Targeting", "Smoothness", "Changes how gradual the aim movement is."},
        {"Targeting", "FOV / FOV ring", "Sets the aiming field of view and optionally draws its outline."},
        {"Targeting", "Target switch threshold", "Controls when the selected target changes."},
        {"Targeting", "Reaction delay", "Sets the delay before aim movement starts."},
        {"Targeting", "Target players / enemies / team", "Choose which player groups are eligible."},
        {"Targeting", "Wallbang check / max wall thickness", "Controls the wall-related targeting check and its thickness limit."},
        {"Aim movement", "Humanisation / strength / presets", "Groups controls for the movement style."},
        {"Aim movement", "Overshoot / first-shot whiff", "Controls simulated movement beyond or short of the selected point."},
        {"Aim movement", "Lead / latency", "Settings related to target motion and timing."},
        {"Aim movement", "Hand shake / correction damping", "Controls movement variation and settling."},
        {"Aim movement", "Deadzone / pitch looseness", "Settings for small movements and vertical movement."},
        {"Aim movement", "Max turn speed / reaction jitter", "Limits movement speed and varies the reaction delay."},
        {"Aim movement", "Recoil visual / recoil control", "Displays recoil information or changes recoil compensation."},
        {"Aim movement", "Recoil X / Y", "Separate horizontal and vertical recoil settings."},
        {"Triggerbot", "Enable Triggerbot", "Automatically triggers firing under its configured conditions."},
        {"Triggerbot", "Trigger key / mode", "Sets the activation input and mode."},
        {"Triggerbot", "Head only", "Restricts eligible hit locations."},
        {"Triggerbot", "Trigger delay / hit chance", "Controls firing delay and the estimated hit-chance setting."},
        {"Player visuals", "ESP enabled / team check", "Main player overlay switch and team filter."},
        {"Player visuals", "Box / box type / box style / box fill", "Controls the shape, outline and interior of player boxes."},
        {"Player visuals", "Player name", "Displays player names and changes label text colour."},
        {"Player visuals", "Health bar / armour bar", "Displays health and armour with selectable styles and optional numbers."},
        {"Player visuals", "Skeleton / joint dots / thickness", "Displays a skeleton outline with adjustable line styling."},
        {"Player visuals", "View direction / view line length", "Draws a line indicating the direction a player faces."},
        {"Player visuals", "Head circle / size", "Draws a circle around the head with adjustable size."},
        {"Player visuals", "Weapon / weapon badge accent", "Displays weapon names or icons and changes badge colour."},
        {"Player details", "Player glow / distance / intensity", "Highlights player outlines and controls the glow appearance."},
        {"Player details", "Ammo count / defuse kit", "Displays ammunition information and defuse kit status."},
        {"Player details", "Player status / status flags", "Displays available scoped, defusing, reloading or flashed indicators."},
        {"Player indicators", "Distance label", "Displays the distance to a player."},
        {"Player indicators", "Snap lines / style / origin", "Draws connecting lines with selectable style and starting position."},
        {"Player indicators", "Off-screen arrows / size / distance", "Shows directional markers for players outside the view."},
        {"Visual effects", "Health-based box colour / soft box glow", "Changes box colour or adds a soft outline glow."},
        {"Visual effects", "Match theme menu", "Uses the menu accent for the visual palette."},
        {"Visual effects", "Sound ESP", "Displays supported sound indicators."},
        {"Visual effects", "Enemies / teammates / colour teammates as enemies", "Filters and styles the sound indicators."},
        {"Visual effects", "Range / dim when occluded", "Controls the sound display range and dimming option."},
        {"Chams", "Style / visible / behind walls", "Controls the model highlighting style and colour options."},
        {"Camera & view", "Custom crosshair / size / thickness", "Draws a custom dot, cross or ring with adjustable dimensions."},
        {"Camera & view", "FOV changer / camera FOV", "Changes the camera field-of-view setting."},
        {"Camera & view", "Third person", "Selects an alternate camera view."},
        {"Camera & view", "Radar / live browser radar", "Provides radar-related display options."},
        {"World", "Dropped weapons / dropped bomb", "Controls item and bomb labels."},
        {"World", "Hostages / other entities", "Controls labels for supported world entities."},
        {"World", "Grenade prediction / trajectory options", "Displays a predicted grenade path and optional path markers."},
        {"World", "Path thickness / bounce markers / endpoint marker / flight time / path glow", "Changes the trajectory display appearance."},
        {"World", "Max distance", "Limits the distance used for world visuals."},
        {"World", "Skybox / sky colour / tint strength", "Changes sky tint appearance."},
        {"World", "Night Mode / exposure", "Changes the world lighting appearance."},
        {"Skin Studio", "Weapons / knives / gloves / other", "Browse the available cosmetic categories."},
        {"Skin Studio", "Float / wear / pattern seed", "Adjust the selected cosmetic preview properties."},
        {"Skin Studio", "StatTrak preview / name tag", "Changes the cosmetic counter and label preview."},
        {"Skin Studio", "Remove skin", "Restores the default cosmetic selection."},
        {"Utilities", "Watermark / FPS / clock", "Controls the watermark and information displayed on it."},
        {"Utilities", "Speed counter / speed history", "Displays movement speed and its history."},
        {"Utilities", "Spectator list / weapon scoreboard / preserve killfeed", "Controls match-information displays."},
        {"Utilities", "Bunny Hop / Air Strafe", "Movement-related options."},
        {"Utilities", "Prevent AFK Kick / Auto-Accept Matchmaking", "Match-session automation options."},
        {"Utilities", "Hit sound / volume", "Plays a selected sound for hit feedback."},
        {"Utilities", "Log events", "Displays selected hit, miss, damage, purchase and round events."},
        {"Player List", "Search / sort / group by team", "Browse the connected-player list."},
        {"Player List", "Ignore / prioritise / selected-only ESP", "Per-player targeting and overlay preferences."},
        {"Player List", "Reset to Global", "Clears the selected player's overrides."},
        {"Player List", "Copy SteamID / Open Steam Profile", "Copies an identifier or opens the associated profile."},
        {"Player List", "Public stats / community reputation", "Displays available external player statistics; coverage may vary."},
        {"Settings", "Configurations", "Save and load your settings, choose a startup profile, or transfer settings using the clipboard."},
        {"Settings", "Colour & surface", "Change the menu accent, background, transparency and corner rounding."},
        {"Settings", "Unhook", "Close and detach the menu."},
        {"Settings", "Feature Library", "Read descriptions of features without changing their settings."},
    };
    static char query[128]{};
    static int category = 0;
    ImGui::PushStyleColor(ImGuiCol_Button, arctic_theme::Button());
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, arctic_theme::Tone(arctic_theme::Button(), 1.2f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, arctic_theme::Tone(arctic_theme::Button(), 1.4f));
    const bool openLibrary = arctic_ui::Button("Feature Library", {width, arctic_controls::Grid(ui::ROW_H)});
    ImGui::PopStyleColor(3);
    if (openLibrary) {
        query[0] = '\0';
        category = 0;
        ImGui::OpenPopup("Feature Library###arcticFeatureLibrary");
    }
    if (!ImGui::IsPopupOpen("Feature Library###arcticFeatureLibrary")) return;
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const float unit = arctic_controls::layoutScale;
    const float row = arctic_controls::Grid(ui::ROW_H);
    const float gap = 12.f * unit;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, appearance::Round(12.f) * unit);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, appearance::Round(12.f) * unit);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {18.f * unit, 16.f * unit});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, unit);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, unit);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, appearance::Round(7.f) * unit);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, appearance::Round(8.f) * unit);
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableRounding, appearance::Round(7.f) * unit);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {gap, 7.f * unit});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, arctic_theme::Tone(arctic_theme::Surface(), 1.f, 1.f));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, arctic_theme::Tone(arctic_theme::Surface(), 1.f, 1.f));
    ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, ImVec4(0.f, 0.f, 0.f, .34f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, arctic_theme::Tone(arctic_theme::Panel(), 1.f, 1.f));
    ImGui::PushStyleColor(ImGuiCol_Border, arctic_theme::Border());
    ImGui::PushStyleColor(ImGuiCol_FrameBg, arctic_theme::Button());
    ImGui::PushStyleColor(ImGuiCol_Text, arctic_theme::Text());
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, arctic_theme::Muted());
    ImGui::PushStyleColor(ImGuiCol_Button, arctic_theme::Button());
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, arctic_theme::Tone(arctic_theme::Button(), 1.2f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, arctic_theme::Tone(arctic_theme::Button(), 1.4f));
    ImGui::PushStyleColor(ImGuiCol_Header, arctic_theme::Tone(arctic_theme::Accent(), 1.f, .22f));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, arctic_theme::Tone(arctic_theme::Accent(), 1.f, .13f));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, arctic_theme::Tone(arctic_theme::Accent(), 1.f, .32f));
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {.5f, .5f});
    ImGui::SetNextWindowSize({std::max(1.f, std::min(740.f * scale, display.x - 24.f)),
                              std::max(1.f, std::min(540.f * scale, display.y - 24.f))}, ImGuiCond_Always);
    if (ImGui::BeginPopupModal("Feature Library###arcticFeatureLibrary", nullptr,
                              ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoResize |
                              ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar)) {
        ImGui::PushID("featureLibrary");
        const ImVec2 header = ImGui::GetCursorScreenPos();
        const float contentWidth = ImGui::GetContentRegionAvail().x;
        const ImVec2 windowAt = ImGui::GetWindowPos();
        const ImVec2 windowSize = ImGui::GetWindowSize();
        const float headerBottom = header.y + row + gap;
        auto* headerDraw = ImGui::GetWindowDrawList();
        headerDraw->PushClipRect(windowAt, {windowAt.x + windowSize.x, windowAt.y + windowSize.y}, false);
        headerDraw->AddRectFilled({windowAt.x + 1.f, windowAt.y + 1.f},
                                  {windowAt.x + windowSize.x - 1.f, headerBottom},
                                  ImGui::GetColorU32(arctic_theme::Header()),
                                  appearance::Round(12.f) * unit, ImDrawFlags_RoundCornersTop);
        headerDraw->AddLine({windowAt.x + 1.f, headerBottom},
                            {windowAt.x + windowSize.x - 1.f, headerBottom},
                            ImGui::GetColorU32(arctic_theme::Accent()), 1.5f * unit);
        headerDraw->PopClipRect();
        ImFont* headerFont = ImGui::GetFont();
        const float brandSize = appearance::Font(23.f) * unit;
        const float captionSize = appearance::Font(13.f) * unit;
        const auto brand = headerFont->CalcTextSizeA(brandSize, FLT_MAX, 0, "ARCTIC");
        const char* caption = "CS2  /  FEATURE LIBRARY";
        const auto captionText = headerFont->CalcTextSizeA(captionSize, FLT_MAX, 0, caption);
        const float centerY = header.y + row * .5f;
        arctic_ui::Text(headerDraw, headerFont, brandSize,
            {header.x, centerY - brand.y * .5f}, ImGui::GetColorU32(arctic_theme::Text()), "ARCTIC");
        const float dividerX = header.x + brand.x + gap;
        headerDraw->AddLine({dividerX, centerY - captionText.y * .5f},
                            {dividerX, centerY + captionText.y * .5f},
                            ImGui::GetColorU32(arctic_theme::Accent()), unit);
        arctic_ui::Text(headerDraw, headerFont, captionSize,
            {dividerX + gap, centerY - captionText.y * .5f},
            ImGui::GetColorU32(arctic_theme::Accent()), caption);
        const float closeWidth = 104.f * unit;
        ImGui::SetCursorScreenPos({header.x + contentWidth - closeWidth, header.y});
        if (arctic_ui::Button("Back", {closeWidth, row}) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();
        ImGui::SetCursorScreenPos({header.x, headerBottom});
        ImGui::Dummy({0.f, 5.f * unit});
        ImGui::PushFont(ImGui::GetFont(), appearance::Font(arctic_controls::LabelSize) * unit);
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##librarySearch", "Search all features...", query, sizeof(query));
        static constexpr const char* categories[] = {"All", "Ragebot", "Targeting", "Aim movement", "Triggerbot", "Player visuals", "Player details", "Player indicators", "Visual effects", "Chams", "Camera & view", "World", "Skin Studio", "Utilities", "Player List", "Settings"};
        auto lower = [](std::string value) {
            for (char& c : value)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return value;
        };
        const std::string needle = lower(query);
        const float bodyHeight = std::max(1.f, ImGui::GetContentRegionAvail().y);
        const float navWidth = std::max(1.f, std::min(165.f * unit, contentWidth * .32f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {12.f * unit, 12.f * unit});
        if (ImGui::BeginChild("##libraryNavigation", {navWidth, bodyHeight}, ImGuiChildFlags_Borders)) {
            ImGui::TextDisabled("CATEGORIES");
            ImGui::Spacing();
            for (int i = 0; i < IM_ARRAYSIZE(categories); ++i) {
                ImGui::PushID(i);
                if (ImGui::Selectable(categories[i], category == i, 0, {0.f, row * .88f}))
                    category = i;
                ImGui::PopID();
            }
        }
        ImGui::EndChild();
        ImGui::SameLine(0.f, gap);
        if (ImGui::BeginChild("##libraryEntries", {0.f, bodyHeight}, ImGuiChildFlags_Borders)) {
            ImGui::PushFont(ImGui::GetFont(), appearance::Font(19.f) * unit);
            ImGui::TextUnformatted(category == 0 ? "All features" : categories[category]);
            ImGui::PopFont();
            ImGui::TextDisabled("Feature reference");
            ImGui::Separator();
            const char* previous = nullptr;
            int count = 0;
            for (const auto& entry : entries) {
                if (category != 0 && std::strcmp(categories[category], entry.category) != 0) continue;
                if (!needle.empty() && lower(std::string(entry.category) + " " + entry.name + " " +
                                              entry.description).find(needle) == std::string::npos) continue;
                if (!previous || std::strcmp(previous, entry.category) != 0) {
                    ImGui::Spacing();
                    ImGui::TextColored(arctic_theme::Accent(), "%s", entry.category);
                    previous = entry.category;
                }
                ImGui::PushFont(ImGui::GetFont(), appearance::Font(14.f) * unit);
                ImGui::TextUnformatted(entry.name);
                ImGui::PopFont();
                ImGui::PushStyleColor(ImGuiCol_Text, arctic_theme::Muted());
                ImGui::TextWrapped("%s", entry.description);
                ImGui::PopStyleColor();
                ImGui::Spacing();
                ImGui::Separator();
                ++count;
            }
            if (!count) ImGui::TextDisabled("No matching features.");
            ImGui::Spacing();
            ImGui::TextDisabled("%s", "Descriptions explain the purpose of menu controls. Availability depends on the current build.");
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopFont();
        ImGui::PopID();
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(14);
    ImGui::PopStyleVar(9);
}
} // namespace

namespace arctic_settings {
using namespace arctic_menu;
std::string configStatus, selectedConfig;
char configName[49] = "My config";
std::vector<std::string> configNames;
bool configsInitialized = false;

template <class Visitor> void VisitConfig(Visitor visit) {
    appearance::Visit(appearance::options, visit);
    visit("espEnabled", espEnabled);
    visit("nativeRadarEnabled", nativeRadarEnabled);
    visit("espRange", espRange);
    visit("espBoxStyle", espBoxStyle);
    visit("espBarStyle", espBarStyle);
    visit("espSnapStyle", espSnapStyle);
    visit("espBarValues", espBarValues);
    visit("espArmorBarStyle", espArmorBarStyle);
    visit("espArmorBarValues", espArmorBarValues);
    visit("espSnapOrigin", espSnapOrigin);
    visit("espBoxThickness", espBoxThickness);
    visit("espHealthBoxColour", espHealthBoxColour);
    visit("espBoxGlow", espBoxGlow);
    visit("espBoxGlowStrength", espBoxGlowStrength);
    visit("espSkeletonJoints", espSkeletonJoints);
    visit("espOffscreenArrows", espOffscreenArrows);
    visit("espOffscreenDistance", espOffscreenDistance);
    visit("espOffscreenArrowSize", espOffscreenArrowSize);
    visit("nightModeEnabled", nightModeEnabled);
    visit("nightExposure", nightExposure);
    visit("skyboxEnabled", skyboxEnabled);
    visit("skyboxTintPreset", skyboxTintPreset);
    visit("skyboxTintStrength", skyboxTintStrength);
    visit("chamsMode", chamsMode);
    visit("weaponLabelMode", weaponLabelMode);
    visit("chamsInView", chamsInView);
    visit("chamsBehindWalls", chamsBehindWalls);
    aim_profiles::Visit(aimSettings, triggerSettings, soundSettings, visit);
    for (int i = 0; i < 4; ++i)
        visit(std::string("espLeft.") + std::to_string(i), espLeft[i]);
    visit("espBoxFill", espBoxFill);
    visit("espExperimentalTint", espExperimentalTint);
    for (int i = 0; i < 4; ++i)
        visit(std::string("espRight.") + std::to_string(i), espRight[i]);
    for (int i = 0; i < 5; ++i)
        visit(std::string("espExtras.") + std::to_string(i), espExtras[i]);
    for (int i = 0; i < 5; ++i)
        visit(std::string("espDetails.") + std::to_string(i), espDetails[i]);
    for (int i = 0; i < IM_ARRAYSIZE(miscMovement); ++i)
        visit(std::string("miscMovement.") + std::to_string(i), miscMovement[i]);
    visit("miscUntrustedMode", miscUntrustedMode);
    visit("miscCrosshair", miscCrosshair);
    visit("miscCrosshairSize", miscCrosshairSize);
    visit("miscCrosshairThickness", miscCrosshairThickness);
    for (int i = 2; i < 8; ++i)
        visit(std::string("miscFeatures.") + std::to_string(i), miscFeatures[i]);
    for (int i = 0; i < 5; ++i)
        visit(std::string("miscLogEvents.") + std::to_string(i), miscLogEvents[i]);
    for (int i = 0; i < 4; ++i)
        visit(std::string("settingsLeft.") + std::to_string(i), settingsLeft[i]);
    auto& menuColour = arctic_theme::MenuColour();
    visit("menuRgb", arctic_theme::rgbEnabled);
    visit("menuColour.r", menuColour.x);
    visit("menuColour.g", menuColour.y);
    visit("menuColour.b", menuColour.z);
    for (int i = 0; i < 4; ++i)
        visit(std::string("settingsRight.") + std::to_string(i), settingsRight[i]);
    auto colour = [&](const std::string& name, ImVec4& c) {
        visit(name + ".r", c.x);
        visit(name + ".g", c.y);
        visit(name + ".b", c.z);
        visit(name + ".a", c.w);
    };
    colour("colour.box", espPalette.box);
    colour("colour.crosshair", miscCrosshairColour);
    colour("colour.offscreen", espPalette.offscreen);
    colour("colour.nameBackground", espPalette.nameBackground);
    colour("colour.weaponBackground", espPalette.weaponBackground);
    colour("colour.distanceBackground", espPalette.distanceBackground);
    colour("colour.kitBackground", espPalette.kitBackground);
    colour("colour.droppedWeaponBackground", espPalette.droppedWeaponBackground);
    colour("colour.bombBackground", espPalette.bombBackground);
    colour("colour.soundEnemy", soundEspEnemyColour);
    colour("colour.soundFriendly", soundEspFriendlyColour);
    visit("espPlayerStatus", espPlayerStatus);
    visit("espArmorBar", espArmorBar);
    colour("colour.playerStatus", espPlayerStatusColour);
    colour("colour.armor", espArmorColour);
    visit("miscShowFps", miscShowFps);
    visit("miscShowClock", miscShowClock);
    visit("miscShowWatermark", miscShowWatermark);
    visit("miscWeaponScoreboard", miscWeaponScoreboard);
    visit("miscBrowserRadar", miscBrowserRadar);
    visit("miscPreserveKillfeed", miscPreserveKillfeed);
    visit("miscDynamicLight", miscDynamicLight);
    visit("miscSpeedCounter", miscSpeedCounter);
    visit("miscSpeedGraph", miscSpeedGraph);
    visit("spectatorHudX", spectatorHudX);
    visit("spectatorHudY", spectatorHudY);
    visit("miscSpeedHudX", miscSpeedHudX);
    visit("miscSpeedHudY", miscSpeedHudY);
    for (int i = 0; i < esp_layout::Count; ++i) {
        const std::string prefix = std::string("espLayout.") + esp_layout::keys[i] + ".";
        visit(prefix + "x", espLayout[i].x);
        visit(prefix + "y", espLayout[i].y);
        visit(prefix + "scale", espLayout[i].scale);
        visit(prefix + "edge", espLayout[i].edge);
    }
    visit("espHeadCircle", espHeadCircle);
    visit("espHeadCircleSize", espHeadCircleSize);
    visit("grenadePathThickness", grenadePathThickness);
    visit("grenadeBounceMarkers", grenadeBounceMarkers);
    visit("grenadeEndpoint", grenadeEndpoint);
    visit("grenadeFlightTime", grenadeFlightTime);
    visit("grenadePathGlow", grenadePathGlow);
    visit("espSkeletonThickness", espSkeletonThickness);
    visit("espViewDirection", espViewDirection);
    visit("espViewDirectionLength", espViewDirectionLength);
    visit("espAmmoCount", espAmmoCount);
    visit("espStatusScoped", espStatusScoped);
    visit("espStatusDefusing", espStatusDefusing);
    visit("espStatusReloading", espStatusReloading);
    visit("espStatusFlashed", espStatusFlashed);
    colour("colour.viewDirection", espViewDirectionColour);
    colour("colour.headCircle", espHeadCircleColour);
    visit("miscHitSoundFile", miscHitSoundFile);
    visit("miscHitSoundVolume", miscHitSoundVolume);
    visit("miscFovEnabled", miscFovEnabled);
    visit("miscThirdPerson", miscThirdPerson);
    visit("miscUnlockLoadout", miscUnlockLoadout);
    visit("miscCameraFov", miscCameraFov);
    rage::Visit(rage::settings, visit);
    colour("colour.boxFill", espBoxFillColour);
    colour("colour.tint", espTintColour);
    colour("colour.name", espPalette.name);
    colour("colour.health", espPalette.health);
    colour("colour.box3d", espPalette.box3d);
    colour("colour.skeleton", espPalette.skeleton);
    colour("colour.joints", espPalette.joints);
    colour("colour.nameAccent", espPalette.nameAccent);
    colour("colour.badgeAccent", espPalette.badgeAccent);
    colour("colour.distance", espPalette.distance);
    colour("colour.team", espPalette.team);
    colour("colour.snap", espPalette.snap);
    colour("colour.weapon", espPalette.weapon);
    for (int i = 0; i < 4; ++i)
        colour("colour.world." + std::to_string(i), espPalette.world[i]);
    for (int i = 0; i < 5; ++i)
        colour("colour.details." + std::to_string(i), espPalette.details[i]);
    colour("colour.chamsVisibleGlow", chamsVisibleGlow);
    colour("colour.chamsHiddenGlow", chamsHiddenGlow);
    colour("colour.chamsVisible", chamsVisible);
    colour("colour.chamsOccluded", chamsOccluded);
}
namespace {
appearance::Options ReadAppearanceOptions(const ConfigJson& values) {
    appearance::Options result;
    appearance::Visit(result, [&](const char* key, auto& value) {
        if (!values.contains(key))
            return;
        const auto& json = values.at(key);
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, bool>) {
            if (!json.is_boolean())
                throw std::runtime_error("Invalid appearance toggle");
        } else {
            if (!json.is_number() || !std::isfinite(json.get<double>()))
                throw std::runtime_error("Invalid appearance value");
            if constexpr (std::is_same_v<T, int>)
                if (!json.is_number_integer())
                    throw std::runtime_error("Invalid appearance selection");
            double low = 0, high = 1;
            appearance::Bounds(key, low, high);
            const auto number = json.get<double>();
            if (number < low || number > high)
                throw std::runtime_error("Appearance value outside its range");
        }
        value = json.get<T>();
    });
    return result;
}
ConfigJson CapturePanelLayouts() {
    ConfigJson result = ConfigJson::array();
    for (const auto& tab : panel_layouts::Get()) {
        ConfigJson pages = ConfigJson::array();
        for (const auto& columns : tab)
            pages.push_back(columns);
        result.push_back(std::move(pages));
    }
    return result;
}
panel_layouts::Layouts ReadPanelLayouts(const ConfigJson& json) {
    panel_layouts::Layouts result;
    if (!json.is_array() || json.size() > result.size() || json.size() + 1 < result.size())
        throw std::runtime_error("Invalid panel layouts");
    for (std::size_t tab = 0; tab < json.size(); ++tab) {
        if (!json[tab].is_array() || json[tab].size() != 5)
            throw std::runtime_error("Invalid layout pages");
        for (std::size_t page = 0; page < 5; ++page) {
            const auto& columns = json[tab][page];
            if (!columns.is_array() || columns.size() != 2)
                throw std::runtime_error("Invalid layout columns");
            std::set<std::string> seen;
            for (int column = 0; column < 2; ++column) {
                if (!columns[column].is_array() || columns[column].size() > 32)
                    throw std::runtime_error("Too many panels");
                for (const auto& item : columns[column]) {
                    if (!item.is_string())
                        throw std::runtime_error("Invalid panel name");
                    const auto name = item.get<std::string>();
                    if (name.size() > 96 || name.rfind("##", 0) != 0 || !seen.insert(name).second)
                        throw std::runtime_error("Invalid or duplicate panel");
                    result[tab][page][column].push_back(name);
                }
            }
        }
    }
    return result;
}
} // namespace
ConfigJson CaptureAppearance() {
    ConfigJson settings = ConfigJson::object();
    appearance::Visit(appearance::options, [&](const char* key, const auto& value) { settings[key] = value; });
    const auto colour = arctic_theme::MenuColour();
    settings["menuColour.r"] = colour.x;
    settings["menuColour.g"] = colour.y;
    settings["menuColour.b"] = colour.z;
    settings["menuRgb"] = arctic_theme::rgbEnabled;
    settings["animations"] = settingsLeft[0];
    return {
        {"format", "arctic-appearance"}, {"version", 1}, {"settings", settings}, {"layouts", CapturePanelLayouts()}};
}
bool ApplyAppearance(const ConfigJson& json) {
    try {
        if (json.at("format") != "arctic-appearance" || json.at("version") != 1 || !json.at("settings").is_object())
            throw std::runtime_error("Unsupported appearance profile");
        const auto& values = json.at("settings");
        auto next = ReadAppearanceOptions(values);
        auto layouts = ReadPanelLayouts(json.at("layouts"));
        ImVec4 colour = arctic_theme::Rgb(0xFF0066);
        float* channels[] = {&colour.x, &colour.y, &colour.z};
        const char* keys[] = {"menuColour.r", "menuColour.g", "menuColour.b"};
        for (int i = 0; i < 3; ++i) {
            if (!values.at(keys[i]).is_number())
                throw std::runtime_error("Invalid accent colour");
            const float number = values.at(keys[i]).get<float>();
            if (!std::isfinite(number) || number < 0 || number > 1)
                throw std::runtime_error("Invalid accent colour");
            *channels[i] = number;
        }
        if (!values.at("menuRgb").is_boolean() || !values.at("animations").is_boolean())
            throw std::runtime_error("Invalid appearance toggle");
        const bool rgb = values.at("menuRgb").get<bool>(), animations = values.at("animations").get<bool>();
        appearance::options = next;
        arctic_theme::MenuColour() = colour;
        arctic_theme::rgbEnabled = rgb;
        settingsLeft[0] = animations;
        panel_layouts::Get() = std::move(layouts);
        profileSaved = false;
        configStatus = "Appearance loaded.";
        return true;
    } catch (const std::exception& error) {
        configStatus = std::string("Appearance not loaded: ") + error.what();
        return false;
    }
}
void ResetAppearance() {
    appearance::Reset();
    panel_layouts::Reset();
    arctic_theme::MenuColour() = arctic_theme::Rgb(0xFF0066);
    arctic_theme::rgbEnabled = false;
    settingsLeft[0] = false;
    profileSaved = false;
    configStatus = "Appearance reset.";
}

ConfigJson CaptureConfig() {
    ConfigJson j = {{"format", "arctic-menu"}, {"version", 1}, {"settings", ConfigJson::object()}};
    VisitConfig([&](const std::string& key, const auto& value) { j["settings"][key] = value; });
    j["menuLayouts"] = CapturePanelLayouts();
    j["aimCategories"] = aim_profiles::CaptureCategories(aimProfiles);
    j["aimGlobalOverride"] = aimProfiles.globalOverride;
    const auto& skin = skin_changer::Get();
    j["skins"] = {{"weapon", skin.weaponId}, {"group", skin.group}, {"selections", ConfigJson::object()}};
    for (const auto& entry : skin.perWeapon) {
        const auto& v = entry.second;
        j["skins"]["selections"][entry.first] = {
            {"finish", v.skinId}, {"wear", v.wear}, {"seed", v.seed}, {"statTrak", v.statTrak}, {"nameTag", v.nameTag}};
    }
    return j;
}
bool ApplyConfig(const ConfigJson& j) {
    try {
        if (j.at("format") != "arctic-menu" || j.at("version") != 1 || !j.at("settings").is_object())
            throw std::runtime_error("Unsupported config format");
        auto values = j.at("settings");
        const auto nextAppearance = ReadAppearanceOptions(values);
        appearance::Options appearanceDefaults;
        appearance::Visit(appearanceDefaults, [&](const char* key, const auto& value) {
            if (!values.contains(key))
                values[key] = value;
        });
        auto nextLayouts = j.contains("menuLayouts") ? ReadPanelLayouts(j.at("menuLayouts")) : panel_layouts::Layouts{};
        const EspPalette defaults;
        const auto defaultColour = [&](const char* key, const ImVec4& colour) {
            const float channels[] = {colour.x, colour.y, colour.z, colour.w};
            for (int i = 0; i < 4; ++i) {
                const std::string channel = std::string("colour.") + key + "." + "rgba"[i];
                if (!values.contains(channel))
                    values[channel] = channels[i];
            }
        };
        defaultColour("nameBackground", defaults.nameBackground);
        defaultColour("weaponBackground", defaults.weaponBackground);
        defaultColour("distanceBackground", defaults.distanceBackground);
        defaultColour("kitBackground", defaults.kitBackground);
        defaultColour("droppedWeaponBackground", defaults.droppedWeaponBackground);
        defaultColour("bombBackground", defaults.bombBackground);
        defaultColour("crosshair", ImVec4(1.f, 1.f, 1.f, 1.f));
        if (!values.contains("nativeRadarEnabled"))
            values["nativeRadarEnabled"] = false;
        for (const char* element : esp_layout::keys) {
            const std::string prefix = std::string("espLayout.") + element + ".";
            if (!values.contains(prefix + "x"))
                values[prefix + "x"] = 0.f;
            if (!values.contains(prefix + "y"))
                values[prefix + "y"] = 0.f;
            if (!values.contains(prefix + "scale"))
                values[prefix + "scale"] = 1.f;
            if (!values.contains(prefix + "edge"))
                values[prefix + "edge"] = -1;
        }
        if (!values.contains("aim.hitboxes")) {
            const auto& bone = values.at("aim.bone");
            if (!bone.is_number() || bone < 0 || bone > 4 || bone.get<double>() != bone.get<int>())
                throw std::runtime_error("Invalid legacy aim bone");
            values["aim.hitboxes"] = 1 << bone.get<int>();
        }
        if (!values.contains("aim.humanisation"))
            values["aim.humanisation"] = 0.f;
        if (!values.contains("aim.recoilVisual"))
            values["aim.recoilVisual"] = false;
        const auto recoilColour = AimSettings{}.recoilVisualColour;
        if (!values.contains("colour.recoilVisual.r"))
            values["colour.recoilVisual.r"] = recoilColour.x;
        if (!values.contains("colour.recoilVisual.g"))
            values["colour.recoilVisual.g"] = recoilColour.y;
        if (!values.contains("colour.recoilVisual.b"))
            values["colour.recoilVisual.b"] = recoilColour.z;
        if (!values.contains("colour.recoilVisual.a"))
            values["colour.recoilVisual.a"] = recoilColour.w;
        if (!values.contains("aim.recoilX"))
            values["aim.recoilX"] = 100.f;
        if (!values.contains("aim.recoilY"))
            values["aim.recoilY"] = 100.f;
        if (!values.contains("trigger.enabled"))
            values["trigger.enabled"] = false;
        if (!values.contains("trigger.key"))
            values["trigger.key"] = ImGuiKey_MouseX2;
        if (!values.contains("trigger.mode"))
            values["trigger.mode"] = 0;
        if (!values.contains("trigger.headOnly"))
            values["trigger.headOnly"] = false;
        if (!values.contains("trigger.delay"))
            values["trigger.delay"] = 100.f;
        if (!values.contains("trigger.hitchance"))
            values["trigger.hitchance"] = 50.f;
        for (const char* name : {"espBoxStyle", "espBarStyle", "espSnapStyle"})
            if (!values.contains(name))
                values[name] = 0;
        if (!values.contains("espSnapOrigin"))
            values["espSnapOrigin"] = 0;
        if (!values.contains("espBoxThickness"))
            values["espBoxThickness"] = 1.f;
        if (!values.contains("espHealthBoxColour"))
            values["espHealthBoxColour"] = false;
        if (!values.contains("espBoxGlow"))
            values["espBoxGlow"] = false;
        if (!values.contains("espBoxGlowStrength"))
            values["espBoxGlowStrength"] = .45f;
        if (!values.contains("espSkeletonJoints"))
            values["espSkeletonJoints"] = false;
        if (!values.contains("espOffscreenArrows"))
            values["espOffscreenArrows"] = false;
        if (!values.contains("espOffscreenDistance"))
            values["espOffscreenDistance"] = false;
        if (!values.contains("espOffscreenArrowSize"))
            values["espOffscreenArrowSize"] = 13.f;
        defaultColour("offscreen", defaults.offscreen);
        if (!values.contains("espBarValues"))
            values["espBarValues"] = false;
        if (!values.contains("espArmorBarStyle"))
            values["espArmorBarStyle"] = values["espBarStyle"];
        if (!values.contains("espArmorBarValues"))
            values["espArmorBarValues"] = values["espBarValues"];
        if (!values.contains("miscCrosshair"))
            values["miscCrosshair"] = 0;
        if (!values.contains("miscCrosshairSize"))
            values["miscCrosshairSize"] = 5.f;
        if (!values.contains("miscCrosshairThickness"))
            values["miscCrosshairThickness"] = 1.5f;
        if (!values.contains("miscShowFps"))
            values["miscShowFps"] = false;
        if (!values.contains("miscShowClock"))
            values["miscShowClock"] = false;
        if (!values.contains("miscShowWatermark"))
            values["miscShowWatermark"] = true;
        if (!values.contains("miscSpeedCounter"))
            values["miscSpeedCounter"] = false;
        if (!values.contains("miscSpeedGraph"))
            values["miscSpeedGraph"] = false;
        if (!values.contains("spectatorHudX")) values["spectatorHudX"] = 1.f;
        if (!values.contains("spectatorHudY")) values["spectatorHudY"] = 0.f;
        if (!values.contains("miscSpeedHudX"))
            values["miscSpeedHudX"] = 1.f;
        if (!values.contains("miscSpeedHudY"))
            values["miscSpeedHudY"] = 0.f;
        if (!values.contains("miscPreserveKillfeed"))
            values["miscPreserveKillfeed"] = false;
        if (!values.contains("miscDynamicLight"))
            values["miscDynamicLight"] = false;
        if (!values.contains("miscBrowserRadar"))
            values["miscBrowserRadar"] = false;
        if (!values.contains("miscWeaponScoreboard"))
            values["miscWeaponScoreboard"] = false;
        if (!values.contains("grenadePathThickness"))
            values["grenadePathThickness"] = 1.5f;
        for (const char* key : {"grenadeBounceMarkers", "grenadeEndpoint", "grenadeFlightTime"})
            if (!values.contains(key))
                values[key] = false;
        if (!values.contains("grenadePathGlow"))
            values["grenadePathGlow"] = false;
        if (!values.contains("espSkeletonThickness"))
            values["espSkeletonThickness"] = 1.4f;
        if (!values.contains("espViewDirectionLength"))
            values["espViewDirectionLength"] = 50.f;
        for (const char* key : {"espViewDirection", "espAmmoCount"})
            if (!values.contains(key))
                values[key] = false;
        for (const char* key : {"espStatusScoped", "espStatusDefusing", "espStatusReloading", "espStatusFlashed"})
            if (!values.contains(key))
                values[key] = false;
        defaultColour("joints", defaults.joints);
        defaultColour("nameAccent", defaults.nameAccent);
        defaultColour("badgeAccent", defaults.badgeAccent);
        defaultColour("viewDirection", DefaultExtraEspColours.viewDirection);
        if (!values.contains("espHeadCircle"))
            values["espHeadCircle"] = false;
        if (!values.contains("espHeadCircleSize"))
            values["espHeadCircleSize"] = 1.f;
        defaultColour("headCircle", DefaultExtraEspColours.headCircle);
        if (!values.contains("miscHitSoundFile"))
            values["miscHitSoundFile"] = "hit.wav";
        if (!values.contains("miscHitSoundVolume"))
            values["miscHitSoundVolume"] = 100.f;
        if (!values.contains("miscFovEnabled"))
            values["miscFovEnabled"] = false;
        if (!values.contains("miscThirdPerson"))
            values["miscThirdPerson"] = false;
        if (!values.contains("miscUnlockLoadout"))
            values["miscUnlockLoadout"] = false;
        if (!values.contains("miscCameraFov"))
            values["miscCameraFov"] = 90.f;

        {
            rage::Settings rageDefaults;
            rage::Visit(rageDefaults, [&](const char* key, const auto& value) {
                if (!values.contains(key)) values[key] = value;
            });
        }
        if (!values.contains("aim.targetLock"))
            values["aim.targetLock"] = false;
        // New aim settings retain their defaults when loading older profiles.
        if (!values.contains("aim.hitboxPriority"))
            values["aim.hitboxPriority"] = 0;
        if (!values.contains("aim.targetSwitchMargin"))
            values["aim.targetSwitchMargin"] = 1.5f;
        if (!values.contains("aim.showFovCircle"))
            values["aim.showFovCircle"] = false;
        defaultColour("playerStatus", DefaultExtraEspColours.playerStatus);
        defaultColour("armor", DefaultExtraEspColours.armour);
        if (!values.contains("espPlayerStatus"))
            values["espPlayerStatus"] = false;
        if (!values.contains("espArmorBar"))
            values["espArmorBar"] = false;
        if (!values.contains("espBoxFill"))
            values["espBoxFill"] = false;
        if (!values.contains("espExperimentalTint"))
            values["espExperimentalTint"] = false;
        // Existing profiles predate the World Night Mode controls.
        if (!values.contains("nightModeEnabled"))
            values["nightModeEnabled"] = false;
        if (!values.contains("nightExposure"))
            values["nightExposure"] = 0.18f;
        if (!values.contains("skyboxEnabled"))
            values["skyboxEnabled"] = false;
        if (!values.contains("skyboxTintPreset"))
            values["skyboxTintPreset"] = 0;
        if (!values.contains("skyboxTintStrength"))
            values["skyboxTintStrength"] = 3.0f;
        defaultColour("boxFill", DefaultExtraEspColours.boxFill);
        // Old profiles store Global in the existing flat keys; only new movement fields need defaults.
        for (const auto& key : {"aim.overshoot", "aim.tremor", "aim.settle", "aim.deadzone", "aim.pitchLooseness",
                                "aim.maxTurnSpeed", "aim.reactionJitter"})
            if (!values.contains(key))
                values[key] = aim_profiles::Capture(aim_profiles::Profile{}).at(key);
        const auto globalAim = aim_profiles::Read(values);
        const auto categories = j.contains("aimCategories") ? aim_profiles::ReadCategories(j.at("aimCategories"))
                                                            : std::array<aim_profiles::Override, 6>{};
        if (j.contains("aimGlobalOverride") && !j.at("aimGlobalOverride").is_boolean())
            throw std::runtime_error("Invalid global aim override");
        const bool globalOverride = j.value("aimGlobalOverride", std::any_of(categories.begin(), categories.end(),
            [](const auto& entry) { return entry.enabled; }));
        for (const char* key : {"sound.enabled", "sound.enemies", "sound.friendly", "sound.teammatesEnemies"})
            if (!values.contains(key))
                values[key] = false;
        defaultColour("soundEnemy", DefaultExtraEspColours.soundEnemy);
        defaultColour("soundFriendly", DefaultExtraEspColours.soundFriendly);
        const auto defaultMenuColour = arctic_theme::Rgb(0xFF0066);
        if (!values.contains("menuRgb"))
            values["menuRgb"] = false;
        if (!values.contains("menuColour.r"))
            values["menuColour.r"] = defaultMenuColour.x;
        if (!values.contains("menuColour.g"))
            values["menuColour.g"] = defaultMenuColour.y;
        if (!values.contains("menuColour.b"))
            values["menuColour.b"] = defaultMenuColour.z;
        // Validate the entire document before committing any live values.
        VisitConfig([&](const std::string& key, const auto& current) {
            using T = std::decay_t<decltype(current)>;
            if (key == "miscUntrustedMode" && !values.contains(key))
                return;
            if (key.rfind("aim.", 0) == 0 || key.rfind("trigger.", 0) == 0 || key.rfind("sound.", 0) == 0 || key.rfind("colour.recoilVisual.", 0) == 0)
                return;
            const auto& v = values.at(key);
            if constexpr (std::is_same_v<T, bool>) {
                if (!v.is_boolean())
                    throw std::runtime_error("Expected toggle");
            } else if constexpr (std::is_same_v<T, std::string>) {
                if (!v.is_string())
                    throw std::runtime_error("Expected text");
                const auto& name = v.get_ref<const std::string&>();
                if (!name.empty() && !hit_sounds::IsWaveFile(name)) {
                    throw std::runtime_error("Invalid hit sound filename");
                }
            } else {
                if (!v.is_number() || !std::isfinite(v.get<double>()))
                    throw std::runtime_error("Expected finite number");
                double low = 0, high = 1;
                if (appearance::Bounds(key, low, high)) {
                } else if (key.rfind("espLayout.", 0) == 0) {
                    if (key.size() >= 6 && key.compare(key.size() - 6, 6, ".scale") == 0) {
                        low = .5;
                        high = 2;
                    } else if (key.size() >= 5 && key.compare(key.size() - 5, 5, ".edge") == 0) {
                        low = -1;
                        high = 3;
                    } else {
                        low = -2;
                        high = 2;
                    }
                } else if (key == "espHeadCircleSize") {
                    low = .5;
                    high = 2;
                } else if (key == "espRange") {
                    low = 1;
                    high = 100;
                } else if (key == "miscCameraFov") {
                    low = 20;
                    high = 160;
                } else if (rage::Bounds(key, low, high)) {
                    // handled by rage::Bounds
                } else if (key == "miscHitSoundVolume")
                    high = 100;
                else if (key == "miscCrosshair")
                    high = 3;
                else if (key == "espSnapOrigin") {
                    low = 0;
                    high = 2;
                } else if (key == "espBoxThickness") {
                    low = .5;
                    high = 4;
                } else if (key == "espBoxGlowStrength") {
                    low = .1;
                    high = 1;
                } else if (key == "grenadePathThickness") {
                    low = .5;
                    high = 4;
                } else if (key == "espSkeletonThickness") {
                    low = .5;
                    high = 4;
                } else if (key == "espViewDirectionLength") {
                    low = 10;
                    high = 200;
                } else if (key == "espOffscreenArrowSize") {
                    low = 8;
                    high = 24;
                } else if (key == "miscCrosshairSize") {
                    low = 2;
                    high = 16;
                } else if (key == "miscCrosshairThickness") {
                    low = .5;
                    high = 4;
                } else if (key == "nightExposure") {
                    low = 0.05;
                    high = 0.8f;
                } else if (key == "chamsMode")
                    high = 12;
                else if (key == "espBarStyle" || key == "espArmorBarStyle")
                    high = 3;
                else if (key == "espBoxStyle")
                    high = 2;
                else if (key == "weaponLabelMode")
                    high = 2;
                else if (key == "aim.key" || key == "trigger.key") {
                    low = ImGuiKey_NamedKey_BEGIN;
                    high = ImGuiKey_MouseX2;
                } else if (key == "aim.hitboxes") {
                    low = 1;
                    high = 31;
                } else if (key == "aim.humanisation" || key == "aim.recoilX" || key == "aim.recoilY")
                    high = 100;
                else if (key == "aim.smoothness") {
                    low = 1;
                    high = 10;
                } else if (key == "aim.fov") {
                    low = 1;
                    high = 180;
                } else if (key == "aim.reactionDelay" || key == "trigger.delay")
                    high = 500;
                else if (key == "trigger.hitchance")
                    high = 100;
                else if (key == "skyboxTintPreset") {
                    low = 0;
                    high = 7;
                } else if (key == "skyboxTintStrength") {
                    low = 0;
                    high = 8;
                }
                const double number = v.get<double>();
                if (number < low || number > high || (!std::is_floating_point_v<T> && number != std::floor(number)))
                    throw std::runtime_error(key + " outside supported range (" + v.dump() + ")");
            }
        });
        if (!chams_presets::IsEnabledStyle(values.at("chamsMode").get<int>()))
            values["chamsMode"] = 0;
        auto skin = skin_changer::Get();
        skin.perWeapon.clear();
        const auto& skins = j.at("skins");
        skin.weaponId = skins.at("weapon").get<std::string>();
        skin.group = skins.at("group").get<int>();
        const auto& entries = skins.at("selections");
        if (skin.weaponId.size() > 256 || skin.group < 0 || skin.group > 4 || !entries.is_object() ||
            entries.size() > 500)
            throw std::runtime_error("Invalid skin settings");
        for (auto it = entries.begin(); it != entries.end(); ++it) {
            skin_changer::Selection selection;
            const auto& v = it.value();
            selection.skinId = v.at("finish").get<std::string>();
            selection.wear = v.at("wear").get<float>();
            selection.seed = v.at("seed").get<int>();
            selection.statTrak = v.at("statTrak").get<bool>();
            const auto tag = v.at("nameTag").get<std::string>();
            if (it.key().size() > 256 || selection.skinId.size() > 256 || tag.size() > 31 ||
                !std::isfinite(selection.wear) || selection.wear < 0 || selection.wear > 1 || selection.seed < 0 ||
                selection.seed > 1000)
                throw std::runtime_error("Invalid finish settings");
            std::snprintf(selection.nameTag, sizeof(selection.nameTag), "%s", tag.c_str());
            skin.perWeapon[it.key()] = selection;
        }
        VisitConfig([&](const std::string& key, auto& value) {
            using T = std::decay_t<decltype(value)>;
            value = key == "miscUntrustedMode" && !values.contains(key) ? T{} : values.at(key).get<T>();
        });
        appearance::options = nextAppearance;
        panel_layouts::Get() = std::move(nextLayouts);
        aimProfiles.global = globalAim;
        aimProfiles.categories = categories;
        aimProfiles.globalOverride = globalOverride;
        ResetAimState();
        skin_changer::Get() = std::move(skin);
        capturingAimKey = false;
        capturingTriggerKey = false;
        profileSaved = true;
        return true;
    } catch (const std::exception& e) {
        configStatus = std::string("Config not loaded: ") + e.what();
        return false;
    }
}
std::filesystem::path ConfigDirectory() {
    if (const auto overridePath = arctic_environment::Read("ARCTIC_CONFIG_DIR"))
        return *overridePath;
#ifdef _WIN32
    wchar_t documents[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, SHGFP_TYPE_CURRENT, documents)))
        return std::filesystem::path(documents) / "Arctic";
    if (const auto path = arctic_environment::Read("USERPROFILE"))
        return std::filesystem::path(*path) / "Documents" / "Arctic";
#else
    if (const auto path = arctic_environment::Read("HOME"))
        return std::filesystem::path(*path) / "Documents" / "Arctic";
#endif
    return std::filesystem::temp_directory_path() / "Arctic";
}
void MigrateConfigs() {
    if (arctic_environment::Read("ARCTIC_CONFIG_DIR"))
        return;
    try {
        const auto destination = ConfigDirectory();
        std::filesystem::create_directories(destination);
        const auto marker = destination / ".legacy-migrated";
        if (std::filesystem::exists(marker))
            return;
        std::filesystem::path previous;
#ifdef _WIN32
        if (const auto path = arctic_environment::Read("APPDATA"))
            previous = std::filesystem::path(*path) / "Arctic" / "configs";
#else
        if (const auto path = arctic_environment::Read("HOME"))
            previous = std::filesystem::path(*path) / "Library" / "Application Support" / "Arctic" / "configs";
#endif
        if (!previous.empty() && std::filesystem::exists(previous))
            for (const auto& entry : std::filesystem::directory_iterator(previous))
                if (entry.is_regular_file() &&
                    (entry.path().extension() == ".json" || entry.path().filename() == "default.txt"))
                    std::filesystem::copy_file(entry.path(), destination / entry.path().filename(),
                                               std::filesystem::copy_options::skip_existing);
        std::ofstream done(marker);
        done << "1";
    } catch (const std::exception&) {
        configStatus = "Existing configs could not be copied to Documents/Arctic.";
    }
}
std::string SafeConfigName(std::string name) {
    if (name.empty() || name.size() > 48)
        return {};
    for (unsigned char c : name)
        if (!(std::isalnum(c) || c == ' ' || c == '-' || c == '_'))
            return {};
    if (name.find_first_not_of(' ') == std::string::npos)
        return {};
    return name;
}
bool WriteConfigFile(const std::filesystem::path& path, const ConfigJson& j) {
    try {
        std::filesystem::create_directories(path.parent_path());
        auto temporary = path;
        temporary += ".tmp";
        {
            std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
            out << j.dump(2);
            out.close();
            if (!out)
                throw std::runtime_error("Cannot write config");
        }
        // Keep a last-known-good copy before replacing an existing profile.
        std::error_code error;
        if (std::filesystem::exists(path, error) && !error) {
            auto backup = path;
            backup += ".bak";
            std::filesystem::copy_file(path, backup, std::filesystem::copy_options::overwrite_existing, error);
            if (error)
                throw std::runtime_error("Cannot back up config");
        }
        error.clear();
        std::filesystem::rename(temporary, path, error);
        if (error) {
            error.clear();
            std::filesystem::copy_file(temporary, path, std::filesystem::copy_options::overwrite_existing, error);
            if (error)
                throw std::runtime_error("Cannot replace config");
            std::filesystem::remove(temporary, error);
        }
        return true;
    } catch (const std::exception&) {
        configStatus = "Could not save config.";
        return false;
    }
}
bool ReadConfigFile(const std::filesystem::path& path) {
    try {
        if (std::filesystem::file_size(path) > 1024 * 1024)
            throw std::runtime_error("Config is too large");
        std::ifstream input(path);
        return ApplyConfig(ConfigJson::parse(input));
    } catch (const std::exception&) {
        configStatus = "Could not read config JSON.";
        return false;
    }
}
namespace {
void ConfigFailure(const char* action, const std::exception& error) {
    configStatus = std::string(action) + ": " + error.what();
#ifdef _WIN32
    OutputDebugStringA(("ARCTIC config: " + configStatus + "\n").c_str());
#endif
}
}

bool SaveConfig(const std::string& requested) {
    try {
        const auto name = SafeConfigName(requested);
        if (name.empty()) {
            configStatus = "Use letters, numbers, spaces, - or _.";
            return false;
        }
        if (!WriteConfigFile(ConfigDirectory() / (name + ".json"), CaptureConfig()))
            return false;
        selectedConfig = name;
        std::snprintf(configName, sizeof(configName), "%s", name.c_str());
        configStatus = "Config saved.";
        RefreshConfigs();
        return true;
    } catch (const std::exception& error) {
        ConfigFailure("Config save failed", error);
        return false;
    }
}
bool LoadConfig(const std::string& requested) {
    try {
        const std::string name = requested;
        if (name.empty() || SafeConfigName(name) != name) {
            configStatus = "Invalid config name.";
            return false;
        }
        if (!ReadConfigFile(ConfigDirectory() / (name + ".json")))
            return false;
        selectedConfig = name;
        std::snprintf(configName, sizeof(configName), "%s", name.c_str());
        configStatus = "Config loaded.";
        return true;
    } catch (const std::exception& error) {
        ConfigFailure("Config load failed", error);
        return false;
    }
}
void RefreshConfigs() {
    try {
        std::vector<std::string> names;
        std::error_code error;
        const auto directory = ConfigDirectory();
        if (!std::filesystem::exists(directory, error) && !error) {
            configNames.clear();
            return;
        }
        if (error) throw std::filesystem::filesystem_error("Cannot locate config directory", directory, error);
        for (std::filesystem::directory_iterator it(directory, error), end; !error && it != end; it.increment(error)) {
            std::error_code entryError;
            if (it->is_regular_file(entryError) && !entryError && it->path().extension() == ".json") {
                const auto name = it->path().stem().string();
                if (!SafeConfigName(name).empty()) names.push_back(name);
            }
        }
        if (error) throw std::filesystem::filesystem_error("Cannot list configs", directory, error);
        std::sort(names.begin(), names.end());
        configNames.swap(names);
    } catch (const std::exception& error) {
        ConfigFailure("Config list refresh failed", error);
    }
}
bool DeleteConfig(const std::string& name) {
    if (SafeConfigName(name).empty())
        return false;
    try {
        const auto directory = ConfigDirectory();
        std::ifstream in(directory / "default.txt");
        std::string defaultName;
        std::getline(in, defaultName);
        in.close();
        if (!std::filesystem::remove(directory / (name + ".json"))) {
            configStatus = "Config file no longer exists.";
            RefreshConfigs();
            return false;
        }
        if (defaultName == name)
            std::filesystem::remove(directory / "default.txt");
        if (selectedConfig == name)
            selectedConfig.clear();
        RefreshConfigs();
        configStatus = "Config deleted.";
        return true;
    } catch (const std::exception&) {
        configStatus = "Could not delete config.";
        return false;
    }
}
void InitializeConfigs() {
    if (configsInitialized)
        return;
    configsInitialized = true;
    MigrateConfigs();
    RefreshConfigs();
    try {
        std::ifstream in(ConfigDirectory() / "default.txt");
        std::string name;
        std::getline(in, name);
        if (!SafeConfigName(name).empty() && ReadConfigFile(ConfigDirectory() / (name + ".json"))) {
            // Chams requires an explicit choice each session.
            if (chamsMode != 0) {
                chamsMode = 0;
                profileSaved = false;
            }
            selectedConfig = name;
            configStatus = "Default config loaded.";
        }
    } catch (const std::exception&) {
        configStatus = "Default config could not be loaded.";
    }
}

namespace {
enum class ConfigAction { None, Save, Load, Delete, SetDefault, Export, Import, SaveNumbered, Rename, MarkDefault, Duplicate };
struct PendingConfigAction {
    ConfigAction action = ConfigAction::None;
    std::string name;
    std::string newName;
};
PendingConfigAction pendingConfigAction;

void QueueConfigAction(ConfigAction action, const char* name = "", const char* newName = "") {
    try {
        pendingConfigAction = {action, name, newName};
    } catch (const std::exception& error) {
        ConfigFailure("Could not queue config action", error);
    }
}
// Rename the file without applying or changing its contents.
void RenameStoredConfig(const std::string& oldName, const std::string& newName) {
    namespace fs = std::filesystem;
    if (SafeConfigName(oldName) != oldName || oldName.empty() ||
        SafeConfigName(newName) != newName || newName.empty()) {
        configStatus = "Use letters, numbers, spaces, - or _.";
        return;
    }
    if (oldName == newName) return;
    const auto dir = ConfigDirectory();
    const auto source = dir / (oldName + ".json");
    const auto destination = dir / (newName + ".json");
    const auto defaultPath = dir / "default.txt";
    std::error_code ec;
    if (fs::exists(destination, ec) || ec) {
        configStatus = "Config name already exists or is unavailable.";
        return;
    }
    if (!fs::is_regular_file(source, ec) || ec) {
        configStatus = "Original config not found.";
        return;
    }
    std::string defaultName;
    if (fs::exists(defaultPath)) {
        std::ifstream in(defaultPath);
        if (!std::getline(in, defaultName)) {
            configStatus = "Could not read startup default.";
            return;
        }
    }
    // Copy with no overwrite before removing the old name.
    if (!fs::copy_file(source, destination, fs::copy_options::none, ec) || ec) {
        configStatus = "Could not rename config; original preserved.";
        return;
    }
    if (defaultName == oldName) {
        auto temporary = defaultPath;
        temporary += ".rename.tmp";
        std::ofstream out(temporary, std::ios::trunc);
        out << newName;
        out.close();
        if (!out) {
            fs::remove(destination, ec);
            fs::remove(temporary, ec);
            configStatus = "Could not update startup default; original preserved.";
            return;
        }
        fs::rename(temporary, defaultPath, ec);
        if (ec) {
            fs::remove(destination, ec);
            fs::remove(temporary, ec);
            configStatus = "Could not update startup default; original preserved.";
            return;
        }
    }
    ec.clear();
    const bool removed = fs::remove(source, ec);
    if (selectedConfig == oldName) selectedConfig = newName;
    std::snprintf(configName, sizeof(configName), "%s", newName.c_str());
    RefreshConfigs();
    configStatus = removed && !ec ? "Config renamed." : "New name saved; old file retained.";
}
// File management only; neither operation applies a profile.
void MarkStoredDefault(const std::string& name) {
    namespace fs = std::filesystem;
    if (name.empty() || SafeConfigName(name) != name) return;
    const auto dir = ConfigDirectory();
    if (!fs::is_regular_file(dir / (name + ".json"))) {
        configStatus = "Config not found.";
        return;
    }
    auto target = dir / "default.txt";
    auto temporary = dir / "default.txt.tmp";
    std::ofstream out(temporary, std::ios::trunc);
    out << name;
    out.close();
    if (!out) { configStatus = "Could not set default."; return; }
    std::error_code ec;
    fs::rename(temporary, target, ec);
    if (ec) {
        fs::remove(temporary, ec);
        configStatus = "Could not set default.";
        return;
    }
    configStatus = name + " set as default.";
}
void DuplicateStoredConfig(const std::string& name) {
    namespace fs = std::filesystem;
    if (name.empty() || SafeConfigName(name) != name) return;
    const auto dir = ConfigDirectory();
    const auto source = dir / (name + ".json");
    if (!fs::is_regular_file(source)) { configStatus = "Config not found."; return; }
    for (unsigned i = 1; i <= 1000000; ++i) {
        const std::string next = "Config " + std::to_string(i);
        const auto target = dir / (next + ".json");
        if (fs::exists(target)) continue;
        std::error_code ec;
        if (!fs::copy_file(source, target, fs::copy_options::none, ec)) {
            if (ec == std::errc::file_exists) continue;
            configStatus = "Could not duplicate config.";
            return;
        }
        selectedConfig = next;
        std::snprintf(configName, sizeof(configName), "%s", next.c_str());
        RefreshConfigs();
        configStatus = next + " created from " + name + ".";
        return;
    }
    configStatus = "No available numbered config name.";
}
struct SettingsCardScope {
    const std::function<void()>& close;
    ~SettingsCardScope() { close(); }
};
struct ConfigChildScope {
    ~ConfigChildScope() { ImGui::EndChild(); }
};
struct ConfigIdScope {
    explicit ConfigIdScope(const char* id) { ImGui::PushID(id); }
    ~ConfigIdScope() { ImGui::PopID(); }
};
}

void ProcessPendingConfigAction() {
    auto pending = std::move(pendingConfigAction);
    pendingConfigAction = {};
    try {
        switch (pending.action) {
        case ConfigAction::None: break;
        case ConfigAction::Save: SaveConfig(pending.name); break;
        case ConfigAction::SaveNumbered: {
            const auto directory = ConfigDirectory();
            for (unsigned i = 1; i <= 1000000; ++i) {
                const std::string name = "Config " + std::to_string(i);
                if (!std::filesystem::exists(directory / (name + ".json"))) {
                    SaveConfig(name);
                    break;
                }
                if (i == 1000000) configStatus = "No available numbered config name.";
            }
            break;
        }
        case ConfigAction::Rename: RenameStoredConfig(pending.name, pending.newName); break;
        case ConfigAction::MarkDefault: MarkStoredDefault(pending.name); break;
        case ConfigAction::Duplicate: DuplicateStoredConfig(pending.name); break;
        case ConfigAction::Load: LoadConfig(pending.name); break;
        case ConfigAction::Delete: DeleteConfig(pending.name); break;
        case ConfigAction::SetDefault: {
            if (pending.name.empty() || SafeConfigName(pending.name) != pending.name) {
                configStatus = "Invalid config name.";
                break;
            }
            const auto directory = ConfigDirectory();
            if (WriteConfigFile(directory / (pending.name + ".json"), CaptureConfig())) {
                std::ofstream out(directory / "default.txt", std::ios::trunc);
                out << pending.name;
                out.close();
                configStatus = out ? "Current settings saved as startup default." : "Could not set default.";
            }
            break;
        }
        case ConfigAction::Export:
            ImGui::SetClipboardText(CaptureConfig().dump(2).c_str());
            configStatus = "Current settings copied as JSON.";
            break;
        case ConfigAction::Import: {
            const char* clipboard = ImGui::GetClipboardText();
            if (!clipboard || std::strlen(clipboard) > 1024 * 1024)
                throw std::runtime_error("Invalid clipboard size");
            if (ApplyConfig(ConfigJson::parse(clipboard)))
                configStatus = "Config imported. Save it to keep it.";
            break;
        }
        }
    } catch (const std::exception& error) {
        ConfigFailure("Config action failed", error);
    } catch (...) {
        configStatus = "Unknown configuration error.";
    }
}

void RenderProfileConfigMenu(float scale) {
    // Presentation only: keep all config operations in the existing deferred queue.
    const char* popup = "##profileConfig";
    const auto accent = arctic_theme::Accent();
    const float gap = 6.f*scale, rowH = 28.f*scale;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const bool wasOpen = ImGui::IsPopupOpen(popup);
    if (ImGui::Selectable("Config##profileConfigRow", wasOpen,
                          ImGuiSelectableFlags_NoAutoClosePopups, {0.f, rowH})) {
        RefreshConfigs();
        ImGui::OpenPopup(popup);
    }
    arctic_ui::DrawChevron({at.x + width - 12.f*scale, at.y + rowH*.5f}, false,
                           ImGui::GetColorU32(arctic_theme::Text()));
    const bool open = ImGui::IsPopupOpen(popup);
    if (!open) return;
    if (wasOpen || ImGui::IsItemHovered()) {
        // Match the highlighted rounded row without changing the item hit box.
        ImGui::GetWindowDrawList()->AddRect(at, {at.x+width,at.y+rowH},
            ImGui::GetColorU32(arctic_theme::Translucent(accent,.65f)), appearance::Round(7.f)*scale);
    }
    const auto parentPos = ImGui::GetWindowPos();
    const auto parentSize = ImGui::GetWindowSize();
    const auto* viewport = ImGui::GetMainViewport();
    const float popupWidth = std::min(470.f*scale, viewport->WorkSize.x - 16.f*scale);
    const float rightEdge = viewport->WorkPos.x+viewport->WorkSize.x;
    const float nextX = parentPos.x+parentSize.x+2.f*scale;
    const float popupX = std::clamp(nextX+popupWidth <= rightEdge ? nextX : parentPos.x-popupWidth-2.f*scale,
        viewport->WorkPos.x, std::max(viewport->WorkPos.x,rightEdge-popupWidth));
    ImGui::SetNextWindowPos({popupX,parentPos.y+parentSize.y},ImGuiCond_Always,{0.f,1.f});
    ImGui::SetNextWindowSizeConstraints({popupWidth,0.f},
        {popupWidth,std::max(1.f,viewport->WorkSize.y-16.f*scale)});
    if (ImGui::BeginPopup(popup,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoMove|
                                ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoScrollbar)) {
        static std::string startupDefault;
        static std::string renameFrom;
        static char renameText[49]{};
        static bool focusRename = false;
        static std::string confirmName;
        static bool confirmDelete = false;
        if (ImGui::IsWindowAppearing()) {
            confirmName.clear();
            renameFrom.clear();
            focusRename = false;
        }
        try {
            std::ifstream in(ConfigDirectory() / "default.txt");
            startupDefault.clear();
            std::getline(in,startupDefault);
        } catch (...) { startupDefault.clear(); }
        const float h = 25.f*scale;
        const float contentWidth = ImGui::GetContentRegionAvail().x;
        const float titleWidth = std::max(85.f*scale,contentWidth*.23f);
        const bool oneLine = contentWidth >= 360.f*scale;
        const ImVec2 titleAt = ImGui::GetCursorScreenPos();
        auto* draw = ImGui::GetWindowDrawList();
        const ImU32 ink = ImGui::GetColorU32(arctic_theme::Text());
        draw->AddRect({titleAt.x+1.f*scale,titleAt.y+7.f*scale},
                      {titleAt.x+17.f*scale,titleAt.y+19.f*scale},ink,2.f*scale,0,1.2f*scale);
        draw->AddLine({titleAt.x+2.f*scale,titleAt.y+6.f*scale},{titleAt.x+8.f*scale,titleAt.y+6.f*scale},ink,1.2f*scale);
        arctic_ui::Text(draw,ImGui::GetFont(),ImGui::GetFontSize(),{titleAt.x+25.f*scale,titleAt.y+(h-ImGui::GetFontSize())*.5f},ink,"CONFIG");
        ImGui::Dummy({oneLine?titleWidth:contentWidth,h});
        if (oneLine) ImGui::SameLine(0.f,gap);
        const float buttonsWidth = oneLine ? std::max(1.f,ImGui::GetContentRegionAvail().x) : contentWidth;
        const float unit = std::max(1.f,(buttonsWidth-3.f*gap)/4.f);
        ImGui::PushStyleColor(ImGuiCol_Button,accent);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,arctic_theme::HoverAccent());
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,arctic_theme::Tone(accent,.8f));
        const bool hasSelection = std::find(configNames.begin(),configNames.end(),selectedConfig) != configNames.end();
        ImGui::BeginDisabled(!hasSelection);
        if (arctic_ui::Button("Save",{unit,h})) {
            confirmName = selectedConfig;
            confirmDelete = false;
        }
        ImGui::EndDisabled();
        ImGui::PopStyleColor(3);
        ImGui::SameLine(0.f,gap);
        if (arctic_ui::Button("New",{unit,h})) QueueConfigAction(ConfigAction::SaveNumbered);
        ImGui::SameLine(0.f,gap);
        if (arctic_ui::Button("Import",{unit,h})) QueueConfigAction(ConfigAction::Import);
        ImGui::SameLine(0.f,gap);
        if (arctic_ui::Button("Export",{unit,h})) QueueConfigAction(ConfigAction::Export);
        if (!confirmName.empty()) {
            ImGui::TextWrapped("%s %s?",confirmDelete ? "Delete" : "Overwrite",confirmName.c_str());
            if (arctic_ui::Button(confirmDelete ? "Delete##confirmConfig" : "Overwrite##confirmConfig",{100.f*scale,h})) {
                QueueConfigAction(confirmDelete ? ConfigAction::Delete : ConfigAction::Save,confirmName.c_str());
                confirmName.clear();
            }
            ImGui::SameLine(0.f,gap);
            if (arctic_ui::Button("Cancel##confirmConfig",{70.f*scale,h})) confirmName.clear();
        }
        const float listHeight = std::min(6.f,std::max(1.f,float(configNames.size())))*(rowH+gap);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{gap,gap});
        const bool listVisible = ImGui::BeginChild("##profileConfigList",{0.f,listHeight},ImGuiChildFlags_None,
                                      ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
        if (listVisible) {
            arctic_ui::SmoothChildScroll(scale);
            if (configNames.empty()) ImGui::TextDisabled("No saved configs");
            for (const auto& name : configNames) {
                ImGui::PushID(name.c_str());
                const ImVec2 a = ImGui::GetCursorScreenPos();
                const float w = std::max(1.f,ImGui::GetContentRegionAvail().x);
                const ImVec2 b(a.x+w,a.y+rowH);
                const bool editing = renameFrom == name;
                const float actionWidth = 25.f*scale;
                const float mainWidth = std::max(1.f,w-3.f*actionWidth);
                const float textLeft = a.x+29.f*scale;
                const float textRight = std::min(a.x+mainWidth,
                    textLeft+ImGui::CalcTextSize(name.c_str()).x+6.f*scale);
                bool hovered = false;
                if (!editing) {
                    const bool clicked = ImGui::InvisibleButton("##profileConfigItem",{mainWidth,rowH},ImGuiButtonFlags_EnableNav);
                    hovered = ImGui::IsItemHovered();
                    if (clicked || (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))) {
                        selectedConfig = name;
                        std::snprintf(configName,sizeof(configName),"%s",name.c_str());
                    }
                    const bool overName = hovered && ImGui::GetIO().MousePos.x >= textLeft &&
                                          ImGui::GetIO().MousePos.x <= textRight;
                    if (clicked && overName) {
                        renameFrom = name;
                        std::snprintf(renameText,sizeof(renameText),"%s",name.c_str());
                        focusRename = true;
                    } else if (hovered && !overName && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                        QueueConfigAction(ConfigAction::Load,name.c_str());
                    }
                } else {
                    hovered = ImGui::IsMouseHoveringRect(a,b);
                }
                const bool selected = selectedConfig == name;
                const bool isDefault = startupDefault == name;
                auto* rd = ImGui::GetWindowDrawList();
                rd->AddRectFilled(a,b,ImGui::GetColorU32(selected ?
                    arctic_theme::Translucent(accent,.25f) : hovered ? arctic_theme::Button() :
                    arctic_theme::Tone(arctic_theme::Button(),.85f)),appearance::Round(7.f)*scale);
                if (selected)
                    rd->AddRect(a,b,ImGui::GetColorU32(accent),appearance::Round(7.f)*scale,0,scale);
                const ImU32 muted = ImGui::GetColorU32(arctic_theme::Muted());
                const float cy = a.y+rowH*.5f;
                rd->AddRect({a.x+10.f*scale,cy-7.f*scale},{a.x+20.f*scale,cy+7.f*scale},muted,2.f*scale,0,1.1f*scale);
                if (!editing) {
                    rd->PushClipRect({a.x+26.f*scale,a.y},{std::max(a.x+26.f*scale,a.x+mainWidth-2.f*scale),b.y},true);
                    arctic_ui::Text(rd,ImGui::GetFont(),ImGui::GetFontSize(),{a.x+29.f*scale,cy-ImGui::GetFontSize()*.5f},ink,name.c_str());
                    rd->PopClipRect();
                } else {
                    // Submit the icon spacer and rename field as one normal ImGui row.
                    // Do not rewind and restore the cursor after a full-row Dummy:
                    // that can leave an unsubmitted cursor position at EndChild.
                    ImGui::Dummy({26.f*scale,rowH});
                    ImGui::SameLine(0.f,0.f);
                    ImGui::SetNextItemWidth(std::max(1.f,mainWidth-26.f*scale));
                    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{3.f*scale,
                        std::max(0.f,(rowH-ImGui::GetFontSize())*.5f)});
                    if (focusRename) { ImGui::SetKeyboardFocusHere(); focusRename = false; }
                    const bool enter = ImGui::InputText("##renameConfig",renameText,sizeof(renameText),
                        ImGuiInputTextFlags_EnterReturnsTrue|ImGuiInputTextFlags_AutoSelectAll);
                    const bool cancel = ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsItemDeactivated();
                    if (enter) {
                        QueueConfigAction(ConfigAction::Rename,name.c_str(),renameText);
                        renameFrom.clear();
                    } else if (cancel) renameFrom.clear();
                    ImGui::PopStyleVar();
                }
                const auto beginRename = [&] {
                    selectedConfig = name;
                    renameFrom = name;
                    std::snprintf(renameText,sizeof(renameText),"%s",name.c_str());
                    focusRename = true;
                };
                ImGui::SameLine(0.f,0.f);
                const auto pencilAt = ImGui::GetCursorScreenPos();
                if (ImGui::InvisibleButton("##renameAction",{actionWidth,rowH},ImGuiButtonFlags_EnableNav))
                    beginRename();
                const ImU32 pencilInk = ImGui::GetColorU32(ImGui::IsItemHovered() ? accent : arctic_theme::Muted());
                if (selected || ImGui::IsItemHovered()) {
                    const float px = pencilAt.x+actionWidth*.5f;
                    rd->AddLine({px-5.f*scale,cy+5.f*scale},{px+5.f*scale,cy-5.f*scale},pencilInk,2.5f*scale);
                    rd->AddLine({px+2.f*scale,cy-5.f*scale},{px+5.f*scale,cy-2.f*scale},pencilInk,1.f*scale);
                }
                ImGui::SameLine(0.f,0.f);
                const auto starAt = ImGui::GetCursorScreenPos();
                if (ImGui::InvisibleButton("##defaultAction",{actionWidth,rowH},ImGuiButtonFlags_EnableNav))
                    QueueConfigAction(ConfigAction::MarkDefault,name.c_str());
                const bool starHovered = ImGui::IsItemHovered();
                ImVec2 star[10];
                const float cx = starAt.x+actionWidth*.5f;
                for (int i=0;i<10;++i) {
                    const float angle = -1.5707963f+float(i)*.62831853f;
                    const float radius = (i%2 ? 3.4f : 7.f)*scale;
                    star[i] = {cx+std::cos(angle)*radius,cy+std::sin(angle)*radius};
                }
                const ImU32 starInk = ImGui::GetColorU32((isDefault || starHovered)?accent:arctic_theme::Muted());
                if (isDefault)
                    for (int i=0;i<10;++i) rd->AddTriangleFilled({cx,cy},star[i],star[(i+1)%10],starInk);
                rd->AddPolyline(star,10,starInk,ImDrawFlags_Closed,1.1f*scale);
                ImGui::SameLine(0.f,0.f);
                const auto moreAt = ImGui::GetCursorScreenPos();
                if (ImGui::InvisibleButton("##configMore",{actionWidth,rowH},ImGuiButtonFlags_EnableNav))
                    ImGui::OpenPopup("##configActions");
                const ImU32 moreInk = ImGui::GetColorU32(ImGui::IsItemHovered() ? accent : arctic_theme::Muted());
                for (int dot=-1;dot<=1;++dot)
                    rd->AddCircleFilled({moreAt.x+actionWidth*.5f+dot*4.f*scale,cy},1.3f*scale,moreInk,12);
                if (ImGui::BeginPopup("##configActions")) {
                    if (ImGui::MenuItem("Rename")) beginRename();
                    if (ImGui::MenuItem("Duplicate")) QueueConfigAction(ConfigAction::Duplicate,name.c_str());
                    if (ImGui::MenuItem("Delete")) { confirmName = name; confirmDelete = true; }
                    ImGui::EndPopup();
                }
                ImGui::PopID();
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::TextDisabled("%d configuration%s",int(configNames.size()),configNames.size()==1 ? "" : "s");
        if (!configStatus.empty()) ImGui::TextWrapped("%s",configStatus.c_str());
        ImGui::EndPopup();
    }
}

void Render(const PanelContext& context) {
    const float scale = context.scale;
    bool* stopRequested = context.stopRequested;
    const auto beginCard = [&](const char* id, const char* title, int column, int row = 0, int rows = 1) {
        return context.beginCard(id, title, column, row, rows);
    };
    const auto& endCard = context.endCard;
    const auto& check = context.check;
    const auto& reveal = context.reveal;
    // The final action routes through the loader's existing stopRequested path.
    const auto renderUnhookCard = [&]() {
        const bool visible = beginCard("##unhookCard", "Unhook", 1, 1, 2);
        const SettingsCardScope cardScope{endCard};
        if (!visible) return;
        if (arctic_ui::UnhookAction())
            *stopRequested = true;
        reveal("Unhook");
    };
    {
        const bool visible = beginCard("##configCard", "Configurations", 0);
        const SettingsCardScope cardScope{endCard};
        if (visible) {
            const float row = arctic_controls::Grid(ui::ROW_H);
            const float gap = arctic_controls::LayoutGrid(ui::CARD_GUTTER);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {gap, arctic_controls::Grid(ui::ROW_GAP)});
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, arctic_controls::LayoutGrid(ui::CARD_RADIUS));
            ImGui::TextDisabled("Saved settings");
            try {
                {
                    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {gap, 0});
                    const float reserved = 5.f * (row + arctic_controls::Grid(ui::ROW_GAP)) + 2.f * ImGui::GetTextLineHeightWithSpacing();
                    const float listHeight = std::max(1.f, ImGui::GetContentRegionAvail().y - reserved);
                    const bool listVisible = ImGui::BeginChild("##configs", ImVec2(0, listHeight), ImGuiChildFlags_Borders,
                                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                    const ConfigChildScope childScope;
                    if (listVisible) {
                    arctic_ui::SmoothChildScroll(scale);
                    if (configNames.empty())
                        ImGui::TextDisabled("No saved configs yet.");
                    std::string deleteName;
                    for (const auto& name : configNames) {
                        const ConfigIdScope rowId(name.c_str());
                        const bool selected = selectedConfig == name;
                        const float rowWidth = std::max(1.f, ImGui::GetContentRegionAvail().x);
                        const float rowHeight = std::max(1.f, row);
                        const bool showDelete = selected && rowWidth > 32 * scale;
                        const float selectWidth = std::max(1.f, rowWidth - (showDelete ? row : 0.f));
                        const ImVec2 rowAt = ImGui::GetCursorScreenPos();
                        const bool hovered = ImGui::IsMouseHoveringRect(rowAt, ImVec2(rowAt.x + rowWidth, rowAt.y + rowHeight));
                        auto* rowDraw = ImGui::GetWindowDrawList();
                        if (selected || hovered)
                            rowDraw->AddRectFilled(
                                rowAt, ImVec2(rowAt.x + rowWidth, rowAt.y + rowHeight),
                                ImGui::GetColorU32(selected ? arctic_theme::Translucent(arctic_theme::Accent(), .25f)
                                                            : arctic_theme::Button()),
                                appearance::Round(7.f) * scale);
                        if (ImGui::InvisibleButton("Select config", ImVec2(selectWidth, rowHeight),
                                                   ImGuiButtonFlags_EnableNav)) {
                            selectedConfig = name;
                            std::snprintf(configName, sizeof(configName), "%s", name.c_str());
                        }
                        const ImVec2 textSize = ImGui::CalcTextSize(name.c_str());
                        rowDraw->PushClipRect(rowAt, ImVec2(rowAt.x + selectWidth, rowAt.y + rowHeight), true);
                        rowDraw->AddText(
                            ImVec2(rowAt.x + (rowWidth - textSize.x) * .5f, rowAt.y + (rowHeight - textSize.y) * .5f),
                            ImGui::GetColorU32(ImGuiCol_Text), name.c_str());
                        rowDraw->PopClipRect();
                        if (ImGui::IsItemFocused())
                            rowDraw->AddRect(rowAt, ImVec2(rowAt.x + rowWidth, rowAt.y + rowHeight),
                                             ImGui::GetColorU32(arctic_theme::HoverAccent()), appearance::Round(7.f) * scale);
                        if (showDelete) {
                            ImGui::SameLine(0, 4 * scale);
                            const ImVec2 at = ImGui::GetCursorScreenPos();
                            if (ImGui::InvisibleButton("Delete config", ImVec2(row - 4 * scale, rowHeight),
                                                       ImGuiButtonFlags_EnableNav))
                                deleteName = name;
                            const ImU32 ink =
                                ImGui::GetColorU32(ImGui::IsItemHovered() ? ImVec4(1, .4f, .45f, 1) : arctic_theme::Muted());
                            auto point = [&](float x, float y) { return ImVec2(at.x + x * scale, at.y + (y + 2) * scale); };
                            auto* icon = ImGui::GetWindowDrawList();
                            if (ImGui::IsItemHovered() || ImGui::IsItemFocused())
                                icon->AddRectFilled(at, point(24, 24), IM_COL32(118, 44, 59, 55), appearance::Round(5.f) * scale);
                            icon->AddLine(point(5, 7), point(19, 7), ink, 1.4f * scale);
                            icon->AddRect(point(8, 4), point(16, 7), ink, 1.5f * scale, 0, 1.4f * scale);
                            icon->AddRect(point(7, 8), point(17, 20), ink, 2 * scale, 0, 1.4f * scale);
                            icon->AddLine(point(10, 11), point(10, 17), ink, scale);
                            icon->AddLine(point(14, 11), point(14, 17), ink, scale);
                        }
                    }
                    if (!deleteName.empty())
                        QueueConfigAction(ConfigAction::Delete, deleteName.c_str());
                    arctic_ui::ScrollEndShadow(scale);
                    }
                    ImGui::PopStyleVar();
                }
            } catch (const std::exception& error) {
                ConfigFailure("Config list rendering failed", error);
            }
            ImGui::SetNextItemWidth(-1);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {ImGui::GetStyle().FramePadding.x, std::max(0.f, (row - ImGui::GetFontSize()) * .5f)});
            ImGui::InputTextWithHint("##configName", "Config name", configName, sizeof(configName));
            ImGui::PopStyleVar();
            const float actionWidth = std::max(1.f, ImGui::GetContentRegionAvail().x);
            const float saveWidth = std::max(1.f, (actionWidth - gap) * .5f);
            if (arctic_ui::Button("Save", ImVec2(saveWidth, row)))
                QueueConfigAction(ConfigAction::Save, configName);
            ImGui::SameLine();
            ImGui::BeginDisabled(selectedConfig.empty());
            if (arctic_ui::Button("Load", ImVec2(-1, row)))
                QueueConfigAction(ConfigAction::Load, selectedConfig.c_str());
            ImGui::EndDisabled();
            ImGui::BeginDisabled(selectedConfig.empty());
            if (arctic_ui::Button("Set Default", ImVec2(-1, row)))
                QueueConfigAction(ConfigAction::SetDefault, selectedConfig.c_str());
            ImGui::EndDisabled();
            if (arctic_ui::Button("Export to Clipboard", ImVec2(-1, row)))
                QueueConfigAction(ConfigAction::Export);
            if (arctic_ui::Button("Import from Clipboard", ImVec2(-1, row)))
                QueueConfigAction(ConfigAction::Import);
            if (context.revealConfig &&
                (context.revealLabel == "Save" || context.revealLabel == "Load" || context.revealLabel == "Set Default" ||
                 context.revealLabel == "Export to Clipboard" || context.revealLabel == "Import from Clipboard"))
                reveal(context.revealLabel.c_str());
            ImGui::TextWrapped("%s", configStatus.c_str());
            ImGui::PopStyleVar(2);
        }
    }
    if (context.placeLibraryButton) {
        const float width = context.placeLibraryButton();
        if (width > 0.f) DrawFeatureLibrary(scale, width);
    }
    renderUnhookCard();
}
} // namespace arctic_settings
