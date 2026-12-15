#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#ifdef _WIN32
#include "src/visuals/environment/CameraRuntime.hpp"
#include "src/movement/BunnyHop.hpp"
#endif
#include "MenuRgb.hpp"
#include "src/menu/Typography.hpp"
#include "NestedSidebar.hpp"
#include "src/menu/Typography.hpp"
#include "SectionTabs.hpp"
#include "src/menu/Typography.hpp"
#include "ChamsPreview.hpp"
#include "src/menu/Typography.hpp"
#include "PanelLayouts.hpp"
#include "PresentationLayout.hpp"
#include <map>
#include "src/menu/Typography.hpp"
#include "src/settings/Environment.hpp"
#include "src/menu/Typography.hpp"
#include "ColourPicker.hpp"
#if defined(ARCTIC_STANDALONE_PREVIEW) && !defined(_WIN32)
#include "ColourSurface.hpp"
#endif
#include "src/menu/Typography.hpp"
#include "src/menu/VisualEnhancements.hpp"
#include "src/menu/Typography.hpp"
#include "src/visuals/esp/PlayerListState.hpp"
#include "src/menu/Typography.hpp"
#include "src/visuals/esp/PlayerStats.hpp"
#include "src/menu/Typography.hpp"
#include <bitset>
#include "src/menu/Typography.hpp"
#include "src/misc/HitSounds.hpp"
#include "src/menu/Typography.hpp"
#include "src/runtime/Lazy_Static.h"
#include "src/menu/Typography.hpp"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
extern "C" __declspec(dllexport) unsigned long __stdcall ArcticStop();
#include "src/menu/Typography.hpp"
#include <shellapi.h>
#include "src/menu/Typography.hpp"
#pragma comment(lib, "shell32.lib")
#include "src/visuals/esp/EspOverlay.hpp"
#include "src/menu/Typography.hpp"
#include "src/misc/MiscRuntime.hpp"
#include "src/menu/Typography.hpp"
#include <shlobj.h>
#include "src/menu/Typography.hpp"
#include "src/game-state/GsiServer.hpp"
#include "src/menu/Typography.hpp"
#include "src/misc/NativeUtilityEffects.hpp"
#include "src/menu/Typography.hpp"
#include "src/misc/AutoAccept.hpp"
#include "src/menu/Typography.hpp"
#endif
#include "src/menu/Base_Menu.h"
#include "src/menu/Typography.hpp"
#include "src/grenades/Lineups.hpp"
#include "src/menu/Typography.hpp"
#include "src/grenades/LineupsDraw.hpp"
#include "src/menu/Typography.hpp"
#include "src/visuals/esp/BspTrace.hpp"
#include "src/menu/Typography.hpp"
#include "src/grenades/grenade_prediction.h"
#include "src/menu/Typography.hpp"
#include "src/menu/ArcticUiControls.hpp"
#include "src/menu/Typography.hpp"
// <glow:auto>
#include "src/menu/StudioGlowPreview.hpp"
#include "src/menu/Typography.hpp"
#ifdef _WIN32
#include "src/visuals/esp/Glow.h"
#include "src/menu/Typography.hpp"
#else
namespace glow {
inline studio_glow_preview::Options studioGlow;
}
#endif
// </glow:auto>
#include "src/menu/Skin_Changer.h"
#include "src/menu/Typography.hpp"
#include "imgui.h"
#include "src/menu/Typography.hpp"
#include <functional>
#include "src/menu/Typography.hpp"
#include "src/resources/CsgoWeaponIcons.h"
#include "src/menu/Typography.hpp"
#include "src/menu/EspVisualStyle.hpp"
#include "src/menu/Typography.hpp"
#include "src/menu/EspEditorHistory.hpp"
#include "src/menu/Typography.hpp"
#include <algorithm>
#include "src/menu/Typography.hpp"
#include <array>
#include "src/menu/Typography.hpp"
#include <initializer_list>
#include "src/menu/Typography.hpp"
#include <string>
#include "src/menu/Typography.hpp"
#include <string_view>
#include "src/menu/Typography.hpp"
#include <cstdlib>
#include "src/menu/Typography.hpp"
#include <cstdio>
#include "src/menu/Typography.hpp"
#include <sstream>
#include "src/menu/Typography.hpp"
#include <vector>
#include "src/menu/Typography.hpp"
#include <cmath>
#include "src/menu/Typography.hpp"
#ifndef _WIN32
#include <strings.h>
#include "src/menu/Typography.hpp"
#endif
#include "src/menu/Menu_State.hpp"
#include "src/menu/LegitLayout.hpp"
#include "imgui_internal.h"
#include "src/menu/Typography.hpp"
#include "src/settings/Settings.hpp"
#include "src/menu/Typography.hpp"
#include "src/visuals/esp/SoulEffect.hpp"


namespace {
using namespace arctic_menu;
using namespace arctic_settings;
struct MenuSearchResult {
    int tab;
    std::string section, label, keywords;
    int weapon = -1, skin = -1;
};
struct MenuSearchResponse {
    std::vector<MenuSearchResult> results;
    int total = 0;
    int features = 0;
    int catalogue = 0;
};
// Trivial, constant-initialised search index. The DLL may be manually
// mapped, so avoid global/function-static std::string construction for
// menu feature definitions. Convert to owned strings only for matches.
struct MenuSearchDefinition {
    int tab;
    const char* section;
    const char* label;
    const char* keywords;
};
arctic_sidebar::Navigation sidebar;
bool legitRevealPending = false;
bool legitRevealTrigger = false;
int visualSubtab = 0; // Players / World / View / Effects
char menuSearchQuery[96]{};
std::string searchRevealLabel;
int searchRevealTab = -1;
bool searchNeedsScroll = false;
bool searchPopupPending = false;
bool profileAppearanceSearchPending = false;
int playerDetailTab = 0;
double searchHighlightUntil = 0;

MenuSearchResponse SearchEntireMenu(const std::string& query) {
    static constexpr MenuSearchDefinition settings[] = {
        {0, "Triggerbot", "Enable Triggerbot", "automatic fire trigger"},
        {0, "Triggerbot", "Trigger Key", "trigger bind hotkey"},
        {0, "Triggerbot", "Trigger Mode", "trigger hold toggle"},
        {0, "Triggerbot", "Head Only", "trigger head"},
        {0, "Triggerbot", "Trigger Delay (ms)", "trigger time milliseconds"},
        {0, "Triggerbot", "Hit Chance (%)", "trigger spread accuracy"},
        {0, "Profiles", "Global Override",
         "unlock individual weapon category configs rifles smgs pistols snipers shotguns lmgs"},
        {0, "Targeting", "Enable Aimbot", "master aim"},
        {0, "Targeting", "Aim Key", "bind hotkey mouse keyboard"},
        {0, "Targeting", "Aim Mode", "hold toggle"},
        {0, "Targeting", "Aim movement", "humanisation recoil x y horizontal vertical whiff first shot miss"},
        {0, "Targeting", "Hitboxes", "target bone head neck chest stomach pelvis"},
        {0, "Targeting", "Target Lock", "keep current target tracking"},
        {0, "Targeting", "Smoothness", "smooth aim slider"},
        {0, "Targeting", "FOV", "field of view"},
        {0, "Targeting", "Hitbox priority", "nearest head body target bone"},
        {0, "Targeting", "Target switch threshold", "target lock stability switching margin"},
        {0, "Targeting", "Show FOV ring", "aim circle scope overlay visual"},
        {0, "Targeting", "Reaction Delay", "reaction time milliseconds"},
        {0, "Filters & Tweaks", "Target Players", ""},
        {0, "Filters & Tweaks", "Target Enemies Only", ""},
        {0, "Filters & Tweaks", "Target Team", "teammates"},
        {1, "Player visuals", "Skeleton thickness", "bones width line"},
        {1, "Player visuals", "View direction", "eye angles aim line"},
        {1, "Player visuals", "View line length", "eye angles direction distance"},
        {1, "Player indicators", "Player indicators", "distance snap lines off-screen arrows"},
        {1, "Player details", "Ammo count", "ammunition clip bullets magazine"},
        {1, "Player details", "Scoped flag", "status zoom"},
        {1, "Player details", "Defusing flag", "status bomb kit"},
        {1, "Player details", "Reloading flag", "status weapon"},
        {1, "Player details", "Flashed flag", "status flash blind"},
        {1, "Player visuals", "ESP enabled", "master overlay"},
        {1, "Player visuals", "Team check", "team filter"},
        {1, "Player visuals", "Box fill", "tint opacity colour color"},
        {1, "Visual effects", "Model tint", "tint model colour experimental"},
        {1, "Visual effects", "Soul effect", "souls wisps particles dissolve ragdoll ghost death"},
        {1, "Player visuals", "Player name", "names"},
        {1, "Player visuals", "Health bar", "hp health and armour"},
        {1, "Player visuals", "Skeleton", "bones"},
        {1, "Player indicators", "Distance label", "range metres"},
        {5, "World entities", "Hostages", ""},
        {5, "World entities", "Other entities", ""},
        {1, "Chams", "Style", "chams material flat glow metallic matte outlines"},
        {1, "Chams", "Visible", "chams in view colour"},
        {1, "Chams", "Behind walls", "chams occluded colour"},
        {1, "Visual effects", "Visual effects", "box glow health-based box colour skeleton joints"},
        {1, "Player indicators", "Off-screen indicators", "directional player arrows distance size"},
        {1, "Player indicators", "Snap line origin", "bottom centre top source"},
        {1, "View", "Crosshair size", "custom crosshair scale"},
        {1, "View", "Crosshair thickness", "custom crosshair width"},
        {3, "HUD", "Clock on watermark", "time overlay"},
        {1, "Player visuals", "Box style", "full corners rounded"},
        {1, "Player visuals", "Health bar style", "classic gradient segmented dual"},
        {1, "Player visuals", "Health bar values", "health numbers"},
        {1, "Player visuals", "Armour bar style", "armor classic gradient segmented dual"},
        {1, "Player visuals", "Armour bar values", "armor numbers"},
        {1, "Player indicators", "Snap line style", "solid dashed"},
        {1, "Player indicators", "Snap lines", ""},
        {1, "Player visuals", "Weapon", "text icons weapon label"},
        {1, "Player visuals", "Weapon badge accent", "weapon accent colour color"},
        {1, "View", "Trajectory options", "grenade path prediction"},
        {1, "View", "Path thickness", "grenade trajectory width"},
        {1, "View", "Bounce markers", "grenade trajectory collisions"},
        {1, "View", "Endpoint marker", "grenade trajectory landing"},
        {1, "View", "Flight time", "grenade trajectory detonation fuse"},
        {1, "View", "Path glow", "grenade trajectory bloom"},
        {1, "View", "Grenade prediction", "trajectory"},
        {1, "Radar", "In-game radar", "radar minimap"},
        {1, "View", "Night Mode", "world lighting exposure"},
        {1, "Player details", "Defuse kit", ""},
        {3, "Match utilities", "Spectator list", "spectators"},
        {1, "View", "Max distance", "range metres slider"},
        {2, "Finish settings", "Float / Wear",
         "float wear slider factory new minimal wear field tested well worn battle scarred"},
        {2, "Finish settings", "Pattern Seed", "seed pattern slider"},
        {2, "Finish settings", "StatTrak preview", "stat trak kills counter"},
        {2, "Finish settings", "Name Tag", "name"},
        {2, "Finish settings", "Remove skin", "vanilla default finish"},
        {2, "Catalogue", "Weapons", "guns"},
        {2, "Catalogue", "Knives", "knife"},
        {2, "Catalogue", "Gloves", "glove"},
        {2, "Catalogue", "Other", ""},
        {3, "Match utilities", "Prevent AFK Kick", "anti afk"},
        {1, "View", "Camera options", "fov field of view third person camera"},
        {1, "View", "Third Person", "third person camera shoulder chase view"},
        {1, "View", "Third Person Key", "third person camera bind hotkey"},
        {1, "View", "Override scope", "camera scope override"},
        {1, "View", "Override scope Key", "scope bind hotkey"},
        {3, "HUD", "Enable custom HUD", "custom interface hud preview"},
        {3, "HUD", "Speed counter", "velocity movement hud"},
        {3, "HUD", "Speed history", "velocity graph chart hud"},
        {1, "View", "Custom crosshair", "dot cross ring"},
        {3, "HUD", "Weapon scoreboard", "tab hud"},
        {3, "HUD", "Show watermark", "hud watermark"},
        {3, "HUD", "FPS on watermark", "frame rate hud"},
        {3, "Movement", "Untrusted Mode", "unlock movement"},
        {3, "Movement", "Bunny Hop", "hold space bhop"},
        {3, "Movement", "Air Strafe", "hold space auto strafe"},
        {5, "Dropped items", "Dropped weapons", "weapons text icons"},
        {5, "Dropped items", "Dropped bomb", "c4"},
        {1, "View", "Grenade lineups", "smoke flash molotov stand here practice"},
        {1, "Visual effects", "Sound ESP", "footstep audio directional hearing sonar"},
        {3, "Combat feedback", "Hit Sound", "hitsound audio"},
        {3, "Combat feedback", "Hit sound options", "file picker wav audio volume"},
        {3, "Match utilities", "Auto-Accept Matchmaking", "auto accept queue"},
        {3, "Combat feedback", "Log Events", "hits misses damage purchases round events logs"},
        {4, "Configurations", "Save", "json config profile"},
        {4, "Configurations", "Load", "json config profile"},
        {4, "Configurations", "Set Default", "startup config profile"},
        {4, "Configurations", "Export to Clipboard", "json config copy"},
        {4, "Configurations", "Import from Clipboard", "json config paste"},
        {4, "Profile appearance", "Modify menu colour", "theme accent color pink"},
        {4, "Session", "Unhook", "unload detach close exit quit"}};

    // Supplement the original index with controls from every menu page,
    // including nested options, the live player list, World, Radar and Settings.
    static constexpr MenuSearchDefinition additionalFeatures[] = {
        {0, "Navigation", "Legit", "aimbot aim aimlock targeting aim key crosshair combat"},
        {0, "Navigation", "Triggerbot", "Navigation features options settings"},
        {0, "Aim movement", "Strength", "Aim movement features options settings"},
        {0, "Aim movement", "Humanisation", "Aim movement features options settings"},
        {0, "Aim movement", "Off", "Aim movement features options settings"},
        {0, "Aim movement", "Subtle", "Aim movement features options settings"},
        {0, "Aim movement", "Natural", "Aim movement features options settings"},
        {0, "Aim movement", "Sloppy", "Aim movement features options settings"},
        {0, "Aim movement", "Overshoot", "Aim movement features options settings"},
        {0, "Aim movement", "First-shot whiff", "Aim movement features options settings"},
        {0, "Aim movement", "Lead", "Aim movement features options settings"},
        {0, "Aim movement", "Latency", "Aim movement features options settings"},
        {0, "Aim movement", "Hand shake", "Aim movement features options settings"},
        {0, "Aim movement", "Correction damping", "Aim movement features options settings"},
        {0, "Aim movement", "Deadzone", "Aim movement features options settings"},
        {0, "Aim movement", "Pitch looseness", "Aim movement features options settings"},
        {0, "Aim movement", "Max turn speed", "Aim movement features options settings"},
        {0, "Aim movement", "Reaction jitter", "Aim movement features options settings"},
        {0, "Aim movement", "Recoil visual", "Aim movement features options settings"},
        {0, "Aim movement", "Recoil control", "Aim movement features options settings"},
        {0, "Aim movement", "Recoil X", "horizontal recoil compensation"},
        {0, "Aim movement", "Recoil Y", "vertical recoil compensation"},
        {1, "Navigation", "Visuals", "Navigation features options settings"},
        {1, "Navigation", "View", "camera crosshair radar"},
        {1, "Navigation", "Effects", "model glow colours lighting"},
        {1, "Navigation", "Players", "esp overlay player visuals name skeleton boxes chams"},
        {1, "Chams", "Chams", "materials highlight visible hidden model"},
        {1, "Player visuals", "Box", "esp outline player rectangle"},
        {1, "Player visuals", "Box type", "Player visuals features options settings"},
        {1, "Player visuals", "Armour bar", "armor health player visuals features options settings"},
        {1, "Player visuals", "Head circle", "Player visuals features options settings"},
        {1, "Player visuals", "Head circle size", "Player visuals features options settings"},
        {1, "Visual effects", "Health-based box colour", "Visual effects features options settings"},
        {1, "Visual effects", "Soft box glow", "Visual effects features options settings"},
        {1, "Visual effects", "Glow intensity", "Visual effects features options settings"},
        {1, "Player visuals", "Skeleton joint dots", "skeleton joints bones colour color"},
        {1, "Visual effects", "Match theme menu", "esp palette overlay colour color accent pink"},
        {1, "Player indicators", "Off-screen arrows", "Player indicators features options settings"},
        {1, "Player indicators", "Show distance", "Player indicators features options settings"},
        {1, "Player indicators", "Arrow size", "Player indicators features options settings"},
        {1, "Player details", "Player status", "Player details features options settings"},
        {5, "Navigation", "World", "entities items dropped weapons c4 loot grenade hostages"},
        {1, "Radar", "Radar", "ingame minimap live browser"},
        {5, "World entities", "ESP enabled", "master visuals toggle"},
        {1, "View", "Exposure", "Grenades & environment features options settings"},
        {1, "Radar", "Live browser radar", "browser radar live overlay"},
        {3, "Navigation", "Misc", "Navigation features options settings"},
        {3, "Navigation", "Movement", "Navigation features options settings"},
        {3, "Navigation", "HUD", "watermark speed counter scoreboard killfeed"},
        {3, "Navigation", "Match utilities", "Navigation features options settings"},
        {3, "Combat feedback", "Hit sound volume", "Combat feedback features options settings"},
        {3, "Combat feedback", "Hits", "Combat feedback features options settings"},
        {3, "Combat feedback", "Misses", "Combat feedback features options settings"},
        {3, "Combat feedback", "Damage", "Combat feedback features options settings"},
        {3, "Combat feedback", "Purchases", "Combat feedback features options settings"},
        {3, "Combat feedback", "Round Events", "Combat feedback features options settings"},
        {3, "HUD", "Preserve killfeed", "HUD & camera features options settings"},
        {1, "Radar", "Live browser radar", "browser radar live overlay"},
        {1, "Radar", "Open live radar", "HUD & camera features options settings"},
        {1, "View", "FOV Changer", "camera field of view"},
        {1, "View", "Camera FOV", "HUD & camera features options settings"},
        {2, "Navigation", "Skin Studio", "skins finish glove knife weapon skin changer"},
        {2, "Navigation", "Skins", "Navigation features options settings"},
        {2, "Navigation", "Skin changer", "Navigation features options settings"},
        {6, "Navigation", "Player List", "players roster steamid statistics profile prioritize ignore"},
        {6, "Navigation", "Connected players", "Navigation features options settings"},
        {6, "Navigation", "Selected player", "Navigation features options settings"},
        {6, "Connected players", "Search name or SteamID", "Connected players features options settings"},
        {6, "Connected players", "Sort by name", "Connected players features options settings"},
        {6, "Connected players", "Group by team", "Connected players features options settings"},
        {6, "Connected players", "Select player", "Connected players features options settings"},
        {6, "Connected players", "SteamID", "Connected players features options settings"},
        {6, "Selected player", "Controls", "Selected player features options settings"},
        {6, "Selected player", "Visuals", "Selected player features options settings"},
        {6, "Selected player", "Stats", "Selected player features options settings"},
        {6, "Selected player", "Ignore for targeting", "Selected player features options settings"},
        {6, "Selected player", "Prioritise for targeting", "Selected player features options settings"},
        {6, "Selected player", "ESP: selected players only", "Selected player features options settings"},
        {6, "Selected player", "Include in selected-only ESP", "Selected player features options settings"},
        {6, "Selected player", "Hide this player from ESP", "Selected player features options settings"},
        {6, "Selected player", "Reset to Global", "Selected player features options settings"},
        {6, "Selected player", "Copy SteamID", "Selected player features options settings"},
        {6, "Selected player", "Open Steam Profile", "Selected player features options settings"},
        {6, "Selected player", "Steam profile", "Selected player features options settings"},
        {6, "Stats", "Community reputation", "trust network player rating"},
        {6, "Stats", "Community bans", "Stats features options settings"},
        {6, "Stats", "Premier rating", "Stats features options settings"},
        {6, "Stats", "Aim rating", "Stats features options settings"},
        {6, "Stats", "Pre-aim", "Stats features options settings"},
        {6, "Stats", "Reaction time", "Stats features options settings"},
        {6, "Stats", "Leetify", "Stats features options settings"},
        {6, "Stats", "Public stats", "Stats features options settings"},
        {4, "Profile appearance", "Accent preset", "appearance pink ice blue violet mint amber white custom"},
        {4, "Profile appearance", "Accent colour", "appearance customise theme menu look"},
        {4, "Profile appearance", "Panel transparency", "appearance opacity transparent surface"},
        {4, "Profile appearance", "Background style",
         "appearance plain gradient grid hex diagonal dots diamonds crosshatch"},
        {4, "Profile appearance", "Background transparency", "pattern opacity"},
        {4, "Profile appearance", "Background colour", "pattern color tint"},
        {4, "Profile appearance", "Corner rounding", "appearance rounded sharp square frame radius"},
        {4, "Profile appearance", "Feature size", "font text scale controls compact density"},
        {4, "Navigation", "Feature Library", "reference browse descriptions"},
        {4, "Navigation", "Configurations", "Navigation features options settings"},
        {4, "Configurations", "Save current config", "Configurations features options settings"},
        {4, "Configurations", "Reset settings", "Configurations features options settings"}};
    std::string lowered = query;
    std::transform(lowered.begin(), lowered.end(), lowered.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    // Allow the common Australian spelling in searches for armour bars.
    for (std::size_t pos = 0; (pos = lowered.find("armour", pos)) != std::string::npos;)
        lowered.replace(pos, 6, "armor");
    std::vector<std::string> tokens;
    std::istringstream words(lowered);
    std::string token;
    while (words >> token)
        tokens.push_back(token);
    MenuSearchResponse response;
    if (tokens.empty())
        return response;
    constexpr std::size_t maxVisible = 200;
    // Collect feature results and skin-catalogue results separately.
    // Otherwise a broad search can reach the result limit with skins
    // before the user ever sees the menu settings they searched for.
    std::vector<MenuSearchResult> featureMatches;
    std::vector<MenuSearchResult> catalogueMatches;
    featureMatches.reserve(192);
    auto matchesQuery = [&](const MenuSearchResult& result) {
        if (result.tab < 0 || result.tab >= IM_ARRAYSIZE(tabs))
            return false;
        std::string text =
            std::string(tabs[result.tab]) + " " + result.section + " " + result.label + " " + result.keywords;
        std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        for (std::size_t pos = 0; (pos = text.find("armour", pos)) != std::string::npos;)
            text.replace(pos, 6, "armor");
        for (const auto& word : tokens)
            if (text.find(word) == std::string::npos)
                return false;
        return true;
    };
    auto add = [&](MenuSearchResult result, bool catalogueItem) {
        if (!matchesQuery(result))
            return;
        if (catalogueItem)
            catalogueMatches.push_back(std::move(result));
        else
            featureMatches.push_back(std::move(result));
    };
    for (const auto& definition : settings)
        add({definition.tab, definition.section, definition.label, definition.keywords}, false);
    for (const auto& definition : additionalFeatures)
        add({definition.tab, definition.section, definition.label, definition.keywords}, false);
    const auto& catalogue = cs2_catalogue::Get();
    for (int i = 0; i < int(catalogue.weapons.size()); ++i) {
        const auto& weapon = catalogue.weapons[i];
        add({2, "Weapons", weapon.name, weapon.category, i, -1}, true);
    }
    for (int i = 0; i < int(catalogue.skins.size()); ++i) {
        const auto& skin = catalogue.skins[i];
        add({2, "Finishes", skin.name, skin.phase + " " + skin.collections, -1, i}, true);
    }
    const auto rank = [&](const MenuSearchResult& item) {
        std::string label = item.label;
        std::transform(label.begin(), label.end(), label.begin(),
                       [](unsigned char c) { return char(std::tolower(c)); });
        if (label == lowered)
            return 0;
        if (label.rfind(lowered, 0) == 0)
            return 1;
        if (label.find(lowered) != std::string::npos)
            return 2;
        std::string section = item.section;
        std::transform(section.begin(), section.end(), section.begin(),
                       [](unsigned char c) { return char(std::tolower(c)); });
        return section.find(lowered) != std::string::npos ? 3 : 4;
    };
    const auto compare = [&](const MenuSearchResult& a, const MenuSearchResult& b) { return rank(a) < rank(b); };
    std::stable_sort(featureMatches.begin(), featureMatches.end(), compare);
    std::stable_sort(catalogueMatches.begin(), catalogueMatches.end(), compare);
    // Remove duplicate feature entries in the manually maintained index.
    // The two tables intentionally overlap for backwards-compatible terms.
    std::vector<std::string> seenFeatures;
    seenFeatures.reserve(featureMatches.size());
    response.results.reserve(std::min<std::size_t>(maxVisible, featureMatches.size() + catalogueMatches.size()));
    for (auto& item : featureMatches) {
        const std::string key = std::to_string(item.tab) + "|" + item.section + "|" + item.label;
        if (std::find(seenFeatures.begin(), seenFeatures.end(), key) != seenFeatures.end())
            continue;
        seenFeatures.push_back(key);
        if (response.results.size() < maxVisible)
            response.results.push_back(std::move(item));
    }
    response.features = static_cast<int>(seenFeatures.size());
    response.catalogue = static_cast<int>(catalogueMatches.size());
    response.total = response.features + response.catalogue;
    for (auto& item : catalogueMatches) {
        if (response.results.size() >= maxVisible)
            break;
        response.results.push_back(std::move(item));
    }
    return response;
}

void NavigateSearchResult(const MenuSearchResult& result) {
    profileAppearanceSearchPending = result.tab == 4 && result.section == "Profile appearance";
    activeTab = result.tab;
    legitRevealPending = result.tab == 0;
    legitRevealTrigger = result.section == "Triggerbot";
    menuSearchQuery[0] = 0;
    capturingAimKey = false;
    capturingTriggerKey = false;
    if (result.tab < 7)
        sidebar.adopt(result.tab);
    if (result.tab == 5)
        visualSubtab = arctic_sidebar::World;
    if (result.tab == 1) {
        const bool effects = result.section == "Visual effects" || result.label == "Effects" ||
                             result.label == "Visual effects" || result.label == "Model tint";
        const bool view =
            result.section == "View" || result.section == "Radar" || result.label == "View" || result.label == "Radar";
        visualSubtab = effects ? arctic_sidebar::Effects : view ? arctic_sidebar::View : arctic_sidebar::Players;
        sidebar.selected[1] = visualSubtab;
    } else if (result.tab == 4) {
        sidebar.selected[4] = 0;
    } else if (result.tab == 6) {
        playerDetailTab =
            result.section == "Stats" ? 2
            : result.section == "Selected player" &&
                    (result.label == "Visuals" || result.label == "ESP: selected players only" ||
                     result.label == "Include in selected-only ESP" || result.label == "Hide this player from ESP")
                ? 1
                : 0;
    }
    searchRevealTab = result.tab;
    searchRevealLabel = result.label;
    searchNeedsScroll = !profileAppearanceSearchPending;
    searchPopupPending = !profileAppearanceSearchPending;
    searchHighlightUntil = ImGui::GetTime() + 5.0;
    if (result.tab != 2)
        return;
    auto& state = skin_changer::Get();
    auto& catalogue = cs2_catalogue::Get();
    state.weaponSearch[0] = state.skinSearch[0] = 0;
    state.categoryFilter.clear();
    state.rarityFilter.clear();
    int weaponIndex = result.weapon;
    if (result.skin >= 0) {
        const auto& skin = catalogue.skins[result.skin];
        for (int i = 0; i < int(catalogue.weapons.size()); ++i)
            if (catalogue.weapons[i].id == skin.weaponId) {
                weaponIndex = i;
                break;
            }
    }
    if (weaponIndex >= 0) {
        const auto& weapon = catalogue.weapons[weaponIndex];
        state.group = skin_changer::GroupFor(weapon);
        state.weaponId = weapon.id;
        state.scrollWeapon = true;
        if (result.skin >= 0) {
            const auto& skin = catalogue.skins[result.skin];
            auto& chosen = state.perWeapon[weapon.id];
            chosen.skinId = skin.id;
            chosen.wear = skin.hasWearRange ? skin.minFloat : .07f;
            { static unsigned arcticSeedState = 0x9E3779B9u; arcticSeedState = arcticSeedState * 1664525u + 1013904223u; chosen.seed = (int)(ImGui::GetTime() * 997.0) % 1000; } // ARCTIC-SEED // ARCTIC-SEED-RANDOM
            chosen.statTrak = false;
            state.scrollSkin = true;
            profileSaved = false;
        }
    } else if (result.section == "Catalogue") {
        const char* groups[] = {"Weapons", "Knives", "Gloves", "Other"};
        for (int i = 0; i < 4; ++i)
            if (result.label == groups[i]) {
                state.group = i;
                state.weaponId.clear();
                break;
            }
    }
}

// World ESP presentation modes (Off / Text / Icons). Maintain the existing
// enabled booleans so older saved profiles continue to work.
int droppedWeaponLabelMode = 0;
int droppedBombLabelMode = 0;
bool worldModesSynced = false;
bool previousDroppedWeapons = false, previousDroppedBomb = false;

// When a legacy config changes a world toggle, treat an enabled toggle as
// Text unless the user has explicitly selected Icons in this session.
void SyncLegacyWorldLabels() {
    if (!worldModesSynced || previousDroppedWeapons != espRight[0])
        droppedWeaponLabelMode = espRight[0] ? std::max(1, droppedWeaponLabelMode) : 0;
    if (!worldModesSynced || previousDroppedBomb != espDetails[3])
        droppedBombLabelMode = espDetails[3] ? std::max(1, droppedBombLabelMode) : 0;
    previousDroppedWeapons = espRight[0];
    previousDroppedBomb = espDetails[3];
    // Legacy profiles can still contain a chicken ESP toggle. Ignore it.
    espRight[1] = false;
    worldModesSynced = true;
}

ImVec4* editedColour = nullptr;

bool* editedColourEnabled = nullptr;

std::string editedColourTitle;

ImVec2 editedColourPopupPos;

ImU32 ThemeText() {
    return ImGui::ColorConvertFloat4ToU32(arctic_theme::Text());
}
ImU32 ThemeMuted() {
    return ImGui::ColorConvertFloat4ToU32(arctic_theme::Muted());
}
constexpr ImU32 BLUE = IM_COL32(68, 109, 255, 255);
constexpr ImU32 BORDER = IM_COL32(65, 86, 137, 150);
constexpr ImU32 PANEL = IM_COL32(4, 15, 32, 255);
constexpr ImU32 INNER = IM_COL32(16, 30, 53, 255);
constexpr ImU32 LINE = IM_COL32(45, 74, 127, 160);

ImVec4 Color(int r, int g, int b, float a = 1.f) {
    return ImVec4(r / 255.f, g / 255.f, b / 255.f, a);
}

void ApplyEspTheme(ImVec4 accent) {
    ApplyEspPalette(accent);
    glow::studioGlow.visible = EspTone(accent, .12f);
    glow::studioGlow.occluded = EspTone(accent, -.18f);
}

void ResetValues() {
    appearance::Reset();
    panel_layouts::Reset();
    editedColour = nullptr;
    editedColourEnabled = nullptr;
    glow::studioGlow = studio_glow_preview::Options{};
    ApplyEspTheme(DefaultEspAccent);
    espBarStyle = espArmorBarStyle = 3;
    espBoxStyle = espSnapStyle = espSnapOrigin = 0;
    espBoxThickness = 1.f;
    espBarValues = espArmorBarValues = false;
    espHealthBoxColour = espBoxGlow = espSkeletonJoints = false;
    espBoxGlowStrength = .45f;
    espOffscreenArrows = espOffscreenDistance = false;
    espOffscreenArrowSize = 13.f;
    espLayout = {};
    espHeadCircle = false;
    espHeadCircleSize = 1.f;
    grenadePathThickness = 1.5f;
    grenadeBounceMarkers = grenadeEndpoint = grenadeFlightTime = false;
    grenadePathGlow = false;
    espSkeletonThickness = 1.4f;
    espViewDirection = espAmmoCount = false;
    espViewDirectionLength = 50.f;
    espStatusScoped = espStatusDefusing = espStatusReloading = espStatusFlashed = false;
    miscShowWatermark = false;
    miscWeaponScoreboard = false;
    miscBrowserRadar = false;
    miscPreserveKillfeed = miscDynamicLight = false;
    miscSpeedCounter = miscSpeedGraph = false;
    spectatorHudX = 1.f;
    spectatorHudY = 0.f;
    miscSpeedHudX = 1.f;
    miscSpeedHudY = 0.f;
    espPlayerStatus = false;
    espArmorBar = false;
    miscShowFps = miscShowClock = false;
    espBoxFill = false;
    espExperimentalTint = false;
    chamsMode = 0;
    weaponLabelMode = 0;
    chamsInView = false;
    chamsBehindWalls = false;
    droppedWeaponLabelMode = droppedBombLabelMode = 0;
    worldModesSynced = false;
    espEnabled = false;
    nativeRadarEnabled = false;
    aimProfiles = aim_profiles::Store{};
    aimConfigScope = aimConfigCategory = 0;
    capturingAimKey = false;
    capturingTriggerKey = false;
    const bool leftDefault[4] = {false, false, false, false};
    const bool rightDefault[4] = {false, false, false, false};
    for (int i = 0; i < 4; ++i) {
        espLeft[i] = leftDefault[i];
        espRight[i] = rightDefault[i];
        settingsLeft[i] = false;
        settingsRight[i] = false;
    }
    const bool extraDefaults[5] = {false, false, false, false, false};
    const bool detailDefaults[5] = {false, false, false, false, false};
    for (int i = 0; i < 5; ++i) {
        espExtras[i] = extraDefaults[i];
        espDetails[i] = detailDefaults[i];
    }
    for (bool& enabled : miscMovement)
        enabled = false;
    miscCrosshair = 0;
    miscCrosshairSize = 5.f;
    miscCrosshairThickness = 1.5f;
    miscCrosshairColour = ImVec4(1.f, 1.f, 1.f, 1.f);
    // Keep the live detour state in step with the cleared preview values.
    miscUntrustedMode = false;
    miscHitSoundFile = "hit.wav";
    miscHitSoundVolume = 100.f;
    miscFovEnabled = false;
    miscThirdPerson = false;
    miscCameraFov = 90.f;
    for (bool& enabled : miscFeatures)
        enabled = false;
    for (bool& enabled : miscLogEvents)
        enabled = false;
    espRange = 50.f;
    nightModeEnabled = false;
    skyboxEnabled = false;
    skyboxTintPreset = 0;
    skyboxTintStrength = 1.f;
    nightExposure = 0.18f;
    arctic_theme::rgbEnabled = false;
    arctic_theme::MenuColour() = arctic_theme::Rgb(0xFF0066);
    skin_changer::Reset();
    profileSaved = false;
}

// Draw a graident pill with rounded corners
void GradientPill(ImDrawList* d, ImVec2 a, ImVec2 b, float rounding, ImU32 left, ImU32 right) {
    const int first = d->VtxBuffer.Size;
    d->AddRectFilled(a, b, IM_COL32(255, 255, 255, 255), rounding);
    const float span = std::max(1.f, b.x - a.x);
    const int lr = (left >> IM_COL32_R_SHIFT) & 255;
    const int lg = (left >> IM_COL32_G_SHIFT) & 255;
    const int lb = (left >> IM_COL32_B_SHIFT) & 255;
    const int rr = (right >> IM_COL32_R_SHIFT) & 255;
    const int rg = (right >> IM_COL32_G_SHIFT) & 255;
    const int rb = (right >> IM_COL32_B_SHIFT) & 255;
    for (int i = first; i < d->VtxBuffer.Size; ++i) {
        ImDrawVert& v = d->VtxBuffer[i];
        float t = std::max(0.f, std::min(1.f, (v.pos.x - a.x) / span));
        int alpha = (v.col >> IM_COL32_A_SHIFT) & 255;
        v.col = IM_COL32(static_cast<int>(lr + (rr - lr) * t), static_cast<int>(lg + (rg - lg) * t),
                         static_cast<int>(lb + (rb - lb) * t), alpha);
    }
}

// Physics-backed, illustrative arc for the existing ESP preview card.
// This is NOT an in-game prediction: a live throw snapshot + map collision
// provider + world-to-screen projection are required in the runtime.
void DrawTrajectoryPreview(ImDrawList* dl, ImVec2 at, ImVec2 size, ImU32 colour, float scale) {
    using namespace arctic::grenades;
    static const Trajectory sample = [] {
        CollisionProvider flatGround;
        flatGround.hull = [](Vec3 from, Vec3 to, float radius) -> std::optional<TraceResult> {
            if (from.z >= radius && to.z < radius && to.z < from.z) {
                const float fraction = (from.z - radius) / (from.z - to.z);
                return TraceResult{fraction, from + (to - from) * fraction, {0, 0, 1}, true};
            }
            return TraceResult{1.0f, to, {}, false};
        };
        return Simulate({0, 0, 48}, ComputeInitialVelocity({-12, 0, 0}, DefaultThrowSpeed(GrenadeKind::Smoke), 1.0f),
                        GrenadeKind::Smoke, flatGround);
    }();
    if (sample.points.size() < 2)
        return;
    float minX = sample.points.front().x, maxX = minX;
    float maxZ = 48.0f;
    for (const Vec3& v : sample.points) {
        minX = std::min(minX, v.x);
        maxX = std::max(maxX, v.x);
        maxZ = std::max(maxZ, v.z);
    }
    const float dx = std::max(1.0f, maxX - minX);
    const float dz = std::max(1.0f, maxZ);
    auto toScreen = [&](Vec3 v) {
        return ImVec2(at.x + size.x * (.08f + .84f * (v.x - minX) / dx), at.y + size.y * (.80f - .61f * v.z / dz));
    };
    std::vector<ImVec2> path;
    path.reserve(sample.points.size());
    for (const auto& point : sample.points)
        path.push_back(toScreen(point));
    dl->AddPolyline(path.data(), static_cast<int>(path.size()), IM_COL32(0, 0, 0, 225), 4.f * scale);
    dl->AddPolyline(path.data(), static_cast<int>(path.size()), colour, 2.f * scale);
}

// Frame textures are supplied by the runtime's existing image loader.
// Index 0 is front-facing, indexes 1..35 rotate by 10 degrees each.
std::array<ImTextureID, 36> characterRotationFrames{};
bool characterRotationEnabled = false;

// <glow:auto>
// Studio glow controls. The runtime renderer reads this same block.
using glow::studioGlow;
// </glow:auto>

// Render the 36-frame turntable inside the existing ESP preview panel.
// When no turntable textures are registered, retain the original PNG preview.
void DrawVisualsCharacterPreview(ImVec2 at, ImVec2 available) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float scale = ImGui::GetFontSize() / 13.f;
    const ImVec2 end(at.x + available.x, at.y + available.y);
    draw->PushClipRect(at, end, true);
    draw->AddRectFilled(
        at, end, ImGui::GetColorU32(arctic_theme::Tone(arctic_theme::Panel(), appearance::options.previewBrightness)),
        appearance::Round(7) * scale);
    if (appearance::options.previewBackground != 2) {
        // A wall grid fades into a perspective floor, matching the reference studio.
        const float grid = 23.f * scale;
        const float horizon = appearance::options.previewBackground == 1 ? end.y : at.y + available.y * .69f;
        const ImU32 gridColour = ImGui::GetColorU32(arctic_theme::Translucent(arctic_theme::Border(), .30f));
        for (float x = at.x; x < end.x; x += grid)
            draw->AddLine(ImVec2(x, at.y), ImVec2(x, horizon), gridColour);
        for (float y = at.y; y < horizon; y += grid)
            draw->AddLine(ImVec2(at.x, y), ImVec2(end.x, y), gridColour);
        if (appearance::options.previewBackground == 0) {
            const float center = at.x + available.x * .5f;
            for (int line = -8; line <= 8; ++line)
                draw->AddLine(ImVec2(center + line * grid * .35f, horizon), ImVec2(center + line * grid * 2.f, end.y),
                              gridColour);
            for (int line = 1; line <= 9; ++line) {
                const float t = line / 9.f;
                const float y = horizon + (end.y - horizon) * t * t;
                draw->AddLine(ImVec2(at.x, y), ImVec2(end.x, y), gridColour);
            }
        }
    }

    // Fixed framing leaves room around the character for every ESP overlay.
    ImGui::SetCursorScreenPos(at);
    ImGui::Dummy(available);
    const ImTextureID character = catalogue_images::GetVisualsCharacter();
    const ImTextureID mask = catalogue_images::GetVisualsCharacterMask();
    if (!character) {
        arctic_ui::Text(draw, ImVec2(at.x + 16 * scale, at.y + available.y * .43f),
                        ImGui::GetColorU32(arctic_theme::Muted()), "Character preview asset missing");
        draw->PopClipRect();
        return;
    }

    float texW = 455.f, texH = 1077.f;
    catalogue_images::GetSize("visuals-character", &texW, &texH);
    const float aspect = texW / std::max(1.f, texH);
    const float widthLimit = std::max(1.f, available.x - 100.f * scale) / std::max(.01f, aspect);
    const float height = std::max(1.f, std::min({available.y - 64.f * scale, 460.f * scale, widthLimit}) * .85f);
    const float width = height * texW / std::max(1.f, texH);
    const float centerX = at.x + available.x * .5f;
    const float top = at.y + (available.y - height) * .5f;
    const ImVec2 topLeft(centerX - width * .5f, top);
    const ImVec2 topRight(centerX + width * .5f, top);
    const ImVec2 bottomRight(centerX + width * .5f, top + height);
    const ImVec2 bottomLeft(centerX - width * .5f, top + height);
    auto quad = [&](ImTextureID texture, ImU32 tint, float dx = 0.f, float dy = 0.f) {
        if (!texture)
            return;
        draw->AddImageQuad(texture, ImVec2(topLeft.x + dx, topLeft.y + dy), ImVec2(topRight.x + dx, topRight.y + dy),
                           ImVec2(bottomRight.x + dx, bottomRight.y + dy), ImVec2(bottomLeft.x + dx, bottomLeft.y + dy),
                           ImVec2(0, 0), ImVec2(1, 0), ImVec2(1, 1), ImVec2(0, 1), tint);
    };
    if (mask)
        quad(mask, IM_COL32(0, 0, 0, 70), 2 * scale, 4 * scale);
    if (studioGlow.enabled && mask) {
        const ImVec4 tint = studioGlow.matchAccent       ? arctic_theme::Accent()
                            : studioGlow.alternateSample ? studioGlow.occluded
                                                         : studioGlow.visible;
        const float strength = std::clamp(studioGlow.intensity, 0.f, 1.f);
        const float radius = std::clamp(studioGlow.thickness, 1.f, 8.f) * scale;
        for (int ring = 3; ring >= 1; --ring) {
            ImVec4 halo = tint;
            halo.w *= strength * .075f * (4 - ring);
            const float distance = radius * float(ring) / 3.f;
            for (int i = 0; i < 12; ++i) {
                const float angle = float(i) * .5235987756f;
                quad(mask, ImGui::ColorConvertFloat4ToU32(halo), std::cos(angle) * distance,
                     std::sin(angle) * distance);
            }
        }
    }
    quad(character, IM_COL32_WHITE);
    // <glow:auto>
    if (studioGlow.enabled)
        studio_glow_preview::DrawAdditionalPreview(studioGlow, arctic_theme::Accent(), topLeft, bottomRight);
    // </glow:auto>

    // Tight static silhouette bounds, independent of the arm/weapon edges.
    const float cx0 = centerX;
    const float torsoHalfWidth = width * .37f;
    const float margin = 2.f * scale;
    const ImVec2 a(cx0 - torsoHalfWidth - margin, top + 2.f * scale);
    const ImVec2 b(cx0 + torsoHalfWidth + margin, top + height - 2.f * scale);
    const float cx = (a.x + b.x) * .5f, bodyHeight = b.y - a.y;
    auto ink = [](const ImVec4& c) { return ImGui::ColorConvertFloat4ToU32(c); };
    ImFont* font = esp_style::LabelFont();
    const float size = 12 * scale;

    if (espEnabled && espRange >= 12.f) {
        auto chamsLayer = [&](ImVec4 colour, ImVec4 glow, bool hidden) {
            chams_preview::Draw(draw, topLeft, bottomRight, chamsMode, colour, glow, hidden, scale,
                                arctic_ui::animationsEnabled);
        };
        if (chamsMode && mask && chamsInView)
            chamsLayer(chamsVisible, chamsVisibleGlow, false);
        if (chamsMode && mask && chamsBehindWalls) {
            const ImVec2 wallMin(cx, a.y + bodyHeight * .33f), wallMax(b.x + 7 * scale, b.y);
            draw->AddRectFilled(wallMin, wallMax, ImGui::GetColorU32(arctic_theme::Button()), 3 * scale);
            draw->AddRect(wallMin, wallMax, ImGui::GetColorU32(arctic_theme::Border()), 3 * scale);
            draw->PushClipRect(wallMin, wallMax, true);
            chamsLayer(chamsOccluded, chamsHiddenGlow, true);
            draw->PopClipRect();
        }
        esp_layout::Rect box{a, b};
        if (espLeft[0] || espLeft[3]) {
            if (espBoxFill && espLeft[3])
                draw->AddRectFilled(a, b, ink(espBoxFillColour));
            if (espLeft[0]) {
                const ImU32 boxColour =
                    espHealthBoxColour ? esp_style::HealthBoxColour(75, ink(espPalette.box)) : ink(espPalette.box);
                if (espBoxGlow)
                    esp_style::SoftBoxGlow(draw, a, b, boxColour, espBoxGlowStrength,
                                           espBoxStyle == 2 ? 6.f * scale : 0.f);
                visual_enhancements::Box(draw, a, b, boxColour, espBoxStyle, scale,
                                         espBoxFill ? ink(espBoxFillColour) : 0, espBoxThickness);
            }
            if (espLeft[3]) {
                // Two projected rectangle faces connected at each corner.
                // Offset is pronounced even head-on, and rotates with yaw.
                const float radians = 0.f; // Static front-facing image
                const float bodyWidth = b.x - a.x;
                const float side = std::sin(radians);
                const float facing = std::cos(radians);
                const float depthX = (.27f * facing + .26f * side) * bodyWidth;
                const float depthY = -std::max(9.f * scale, bodyWidth * .14f);
                const ImVec2 nearMin(a.x, a.y + 4.f * scale);
                const ImVec2 nearMax(b.x, b.y);
                const ImVec2 farMin(nearMin.x + depthX, nearMin.y + depthY);
                const ImVec2 farMax(nearMax.x + depthX, nearMax.y + depthY);
                if (!espLeft[0])
                    box = {{std::min(nearMin.x, farMin.x), std::min(nearMin.y, farMin.y)},
                           {std::max(nearMax.x, farMax.x), std::max(nearMax.y, farMax.y)}};
                const ImU32 c =
                    espHealthBoxColour ? esp_style::HealthBoxColour(75, ink(espPalette.box3d)) : ink(espPalette.box3d);
                if (espBoxGlow) {
                    esp_style::SoftBoxGlow(draw, farMin, farMax, c, espBoxGlowStrength);
                    esp_style::SoftBoxGlow(draw, nearMin, nearMax, c, espBoxGlowStrength);
                }
                draw->AddRect(farMin, farMax, c, 0.f, 0, espBoxThickness * scale);
                draw->AddRect(nearMin, nearMax, c, 0.f, 0, espBoxThickness * scale);
                for (const ImVec2 v : {nearMin, ImVec2(nearMax.x, nearMin.y), ImVec2(nearMin.x, nearMax.y), nearMax})
                    draw->AddLine(v, ImVec2(v.x + depthX, v.y + depthY), c, espBoxThickness * scale);
            }
        }
        if (espViewDirection) {
            const ImVec2 head(cx, a.y + bodyHeight * .075f);
            const float length = espViewDirectionLength / 50.f * (b.x - a.x) * .45f;
            draw->AddLine(head, {head.x + length, head.y - length * .15f}, ink(espViewDirectionColour), 1.5f * scale);
        }
        if (espHeadCircle)
            esp_style::HeadCircle(draw, ImVec2(cx, a.y + bodyHeight * .075f), bodyHeight, ink(espHeadCircleColour),
                                  espHeadCircleSize, scale);
        const float layoutWidth = box.max.x - box.min.x, layoutHeight = box.max.y - box.min.y;
        const float layoutCenterX = (box.min.x + box.max.x) * .5f, layoutCenterY = (box.min.y + box.max.y) * .5f;
        const float conceptScale = esp_style::DynamicLabelScale(layoutHeight / std::max(scale, .01f));
        const auto bars = esp_layout::PlaceBars(box, espLayout, espLeft[2], espArmorBar, scale, espBarStyle == 3,
                                                conceptScale, espBarValues, espArmorBarStyle, espArmorBarValues);
        std::optional<esp_layout::Rect> nameBounds;
        auto editPlacement = [&](const char* id, esp_layout::Element element, esp_layout::Rect bounds) {
            const ImVec2 min(std::max(bounds.min.x, at.x), std::max(bounds.min.y, at.y));
            const ImVec2 max(std::min(bounds.max.x, end.x), std::min(bounds.max.y, end.y));
            if (max.x <= min.x || max.y <= min.y)
                return;
            ImGui::SetCursorScreenPos(min);
            ImGui::InvisibleButton(id, {max.x - min.x, max.y - min.y});
            const bool hovered = ImGui::IsItemHovered(), active = ImGui::IsItemActive();
            if (hovered || active) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
                draw->AddRect(bounds.min, bounds.max, ImGui::GetColorU32(arctic_theme::Accent()), 3.f * scale);
            }

            // Right-click an individual preview element to reset only its placement.
            if (ImGui::BeginPopupContextItem(id)) {
                ImGui::TextDisabled("Element layout");
                ImGui::Separator();
                if (ImGui::MenuItem("Reset position and scale")) {
                    espLayout[element] = esp_layout::Placement{};
                    profileSaved = false;
                }
                ImGui::EndPopup();
            }
            auto& placement = espLayout[element];
            const auto& io = ImGui::GetIO();
            if (active && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                const auto edge = esp_layout::NearestEdge(box, io.MousePos);
                const bool vertical = esp_layout::Vertical(edge);
                // Snap only near an edge; otherwise retain free placement.
                // A larger threshold makes the preview less frustrating to drag.
                const float snapDistance = 12.f * scale;
                const float distanceToEdge =
                    std::min({std::abs(io.MousePos.x - box.min.x), std::abs(io.MousePos.x - box.max.x),
                              std::abs(io.MousePos.y - box.min.y), std::abs(io.MousePos.y - box.max.y)});
                const bool shouldSnap = distanceToEdge <= snapDistance || io.MousePos.x < box.min.x ||
                                        io.MousePos.x > box.max.x || io.MousePos.y < box.min.y ||
                                        io.MousePos.y > box.max.y;
                placement.edge = shouldSnap ? int(edge) : -1;
                if (element == esp_layout::Name || element == esp_layout::Details) {
                    placement.x = std::clamp((io.MousePos.x - layoutCenterX) / layoutWidth, -.5f, .5f);
                    placement.y = std::clamp((io.MousePos.y - layoutCenterY) / layoutHeight, -.5f, .5f);
                    const float outside = edge == esp_layout::Top      ? box.min.y - at.y
                                          : edge == esp_layout::Bottom ? end.y - box.max.y
                                          : edge == esp_layout::Left   ? box.min.x - at.x
                                                                       : end.x - box.max.x;
                    const float room = std::max(1.f, outside - bars.inset[edge] - 8.f * scale);
                    const float depth = vertical ? bounds.max.x - bounds.min.x : bounds.max.y - bounds.min.y;
                    placement.scale = std::max(.5f, placement.scale * std::min(1.f, room / depth));
                }
                if (shouldSnap) {
                    const auto guide = esp_layout::AlongEdge(box, edge, vertical ? 0.f : layoutWidth,
                                                             vertical ? layoutHeight : 0.f, 0.f, 0.f);
                    draw->AddLine(guide.min, guide.max, ImGui::GetColorU32(arctic_theme::HoverAccent()), 2.5f * scale);
                }
                profileSaved = false;
            }
            if (hovered && io.MouseWheel != 0.f) {
                placement.scale = std::clamp(placement.scale + io.MouseWheel * .1f, .5f, 2.f);
                profileSaved = false;
            }
        };
        if (espLeft[1]) {
            const auto& layout = espLayout[esp_layout::Name];
            const float tagScale =
                scale * layout.scale * esp_style::DynamicLabelScale(layoutHeight / std::max(scale, .01f));
            const float textSize = esp_style::PlayerLabelSize * tagScale;
            const float x = layoutCenterX + layout.x * layoutHeight,
                        top = box.min.y - 3.f * scale * esp_layout::SpacingScale(box, scale) + layout.y * layoutHeight;
            const float width =
                esp_style::LabelFont()->CalcTextSizeA(textSize, FLT_MAX, 0, "Enemy").x + 14.f * tagScale;
            nameBounds = esp_layout::PlaceLabel(box, bars, layout,
                                                {{x - width * .5f, top - textSize}, {x + width * .5f, top}}, scale);
            auto& rect = *nameBounds;
            const float centreX = (box.min.x + box.max.x) * .5f;
            rect.min.x = centreX - width * .5f;
            rect.max.x = centreX + width * .5f;
            esp_style::PlayerName(draw, esp_style::LabelFont(), textSize, "Enemy", centreX, rect.min.y,
                                  ink(espPalette.name), ink(espPalette.nameAccent), tagScale, true);
            editPlacement("##moveName", esp_layout::Name, rect);
        }
        // Demonstrate live bar motion in the draggable character preview.
        // Numeric values share the same animated endpoints as the fill.
        const float phase = std::fmod(float(ImGui::GetTime()), 7.5f);
        const auto transition = [](float t, float begin, float finish, float from, float to) {
            const float p = std::clamp((t - begin) / (finish - begin), 0.f, 1.f);
            const float ease = p * p * (3.f - 2.f * p);
            return from + (to - from) * ease;
        };
        const float previewHealth = phase < 1.f    ? 100.f
                                    : phase < 2.1f ? transition(phase, 1.f, 2.1f, 100.f, 42.f)
                                    : phase < 3.6f ? 42.f
                                    : phase < 5.0f ? transition(phase, 3.6f, 5.0f, 42.f, 84.f)
                                    : phase < 6.0f ? 84.f
                                                   : transition(phase, 6.f, 7.5f, 84.f, 100.f);
        const float previewArmor = phase < 1.f    ? 75.f
                                   : phase < 2.4f ? transition(phase, 1.f, 2.4f, 75.f, 15.f)
                                   : phase < 3.8f ? 15.f
                                   : phase < 5.4f ? transition(phase, 3.8f, 5.4f, 15.f, 65.f)
                                   : phase < 6.1f ? 65.f
                                                  : transition(phase, 6.1f, 7.5f, 65.f, 75.f);
        if (espBarStyle == 3 || espArmorBarStyle == 3)
            visual_enhancements::DrawConceptTracks(draw, bars);
        for (auto element : {esp_layout::Health, esp_layout::Armor}) {
            if ((element == esp_layout::Health && !espLeft[2]) || (element == esp_layout::Armor && !espArmorBar))
                continue;
            const auto rect = bars.bounds[element];
            const bool health = element == esp_layout::Health;
            const int style = health ? espBarStyle : espArmorBarStyle;
            const bool values = health ? espBarValues : espArmorBarValues;
            const float barScale = scale * espLayout[element].scale * (style == 3 ? conceptScale : 1.f);
            visual_enhancements::LayoutBar(draw, rect, bars.edges[element], health ? previewHealth : previewArmor,
                                           ink(health ? espPalette.health : espArmorColour), style, values, barScale,
                                           health, true);
            editPlacement(
                health ? "##moveHealth" : "##moveArmor", element,
                {{rect.min.x - barScale, rect.min.y - barScale}, {rect.max.x + barScale, rect.max.y + barScale}});
        }
        if (espPlayerStatus && espStatusScoped) {
            const float statusSize = 10.f * scale;
            const float statusWidth = font->CalcTextSizeA(statusSize, FLT_MAX, 0, "SCOPED").x;
            esp_style::OutlinedLabel(draw, font, statusSize, "SCOPED", b.x + 4.f * scale + statusWidth * .5f, a.y,
                                     ink(espPlayerStatusColour), scale, true);
        }
        if (espExtras[1]) {
            const ImU32 color = ink(espPalette.skeleton);
            const float bw = b.x - a.x;
            // Bone-line preview; no circular head marker. Side-on poses
            // compress shoulder/hip spacing to track projected limbs.
            const float facing = 1.f;
            const float spread = .10f + .22f * facing;
            auto point = [&](float x, float y) { return ImVec2(cx + x * bw, a.y + y * bodyHeight); };
            auto bone = [&](float x1, float y1, float x2, float y2) {
                draw->AddLine(point(x1, y1), point(x2, y2), color, espSkeletonThickness * scale);
            };
            bone(0, .075f, 0, .17f); // head/neck: line only
            bone(0, .17f, 0, .54f);  // spine
            bone(-spread, .23f, spread, .23f);
            bone(-spread, .23f, -spread * 1.28f, .40f);
            bone(-spread * 1.28f, .40f, -spread * 1.18f, .53f);
            bone(spread, .23f, spread * 1.28f, .40f);
            bone(spread * 1.28f, .40f, spread * 1.18f, .53f);
            bone(-spread * .65f, .54f, spread * .65f, .54f);
            bone(-spread * .65f, .54f, -spread * .70f, .74f);
            bone(-spread * .70f, .74f, -spread * .78f, .96f);
            bone(spread * .65f, .54f, spread * .70f, .74f);
            bone(spread * .70f, .74f, spread * .78f, .96f);
            if (espSkeletonJoints) {
                const ImVec2 markers[] = {point(0, .075f),
                                          point(0, .17f),
                                          point(0, .54f),
                                          point(-spread, .23f),
                                          point(-spread * 1.28f, .40f),
                                          point(-spread * 1.18f, .53f),
                                          point(spread, .23f),
                                          point(spread * 1.28f, .40f),
                                          point(spread * 1.18f, .53f),
                                          point(-spread * .65f, .54f),
                                          point(spread * .65f, .54f),
                                          point(-spread * .70f, .74f),
                                          point(spread * .70f, .74f),
                                          point(-spread * .78f, .96f),
                                          point(spread * .78f, .96f)};
                for (const ImVec2& marker : markers) {
                    draw->AddCircleFilled(marker, 3.1f * scale, IM_COL32(0, 0, 0, 190), 12);
                    draw->AddCircleFilled(marker, 1.8f * scale, ink(espPalette.joints), 12);
                }
            }
        }
        if (espExtras[0])
            visual_enhancements::Line(draw, ImVec2(at.x + available.x * .5f, end.y), ImVec2(cx, b.y),
                                      ink(espPalette.snap), espSnapStyle, 1.f, scale);
        const bool weapon = espExtras[2] && weaponLabelMode != 0;
        const bool distance = espExtras[3], kit = espDetails[2];
        if (weapon || distance || kit || espAmmoCount) {
            auto& layout = espLayout[esp_layout::Details];
            const float detailScale =
                scale * layout.scale * esp_style::DynamicLabelScale(layoutHeight / std::max(scale, .01f));
            const float detailSize = esp_style::PlayerLabelSize * detailScale;
            const float iconSize = esp_style::WeaponIconSize * detailScale;
            ImFont* detailFont = esp_style::LabelFont();
            const char glyph = csgo_icons::Glyph("ak47");
            const char iconText[] = {glyph, 0};
            const bool icon = weaponLabelMode == 2 && glyph && csgo_icons::font &&
                              csgo_icons::font->IsGlyphInFont(static_cast<ImWchar>(glyph));
            const auto row = esp_style::MakeDetailRow(
                {weapon ? (icon ? iconText : "AK-47") : nullptr, icon ? csgo_icons::font : detailFont,
                 icon ? iconSize : detailSize},
                distance ? "24m" : nullptr, espAmmoCount ? "30/90" : nullptr, kit, detailFont, detailSize);
            const auto* parts = row.parts.data();
            const ImVec2 extent(esp_style::DetailRowWidth(parts, row.count, detailScale),
                                esp_style::PlayerDetailsHeight(parts, row.count, detailScale, row.kitIcon));
            const float initialX = layoutCenterX + layout.x * layoutHeight - extent.x * .5f;
            const float initialY =
                box.max.y + 5.f * scale * esp_layout::SpacingScale(box, scale) + layout.y * layoutHeight;
            const auto tag = esp_layout::PlaceLabel(box, bars, layout,
                                                    {{initialX, initialY}, {initialX + extent.x, initialY + extent.y}},
                                                    scale, nameBounds ? &*nameBounds : nullptr);
            esp_style::DrawPlayerDetails(draw, tag.min.x + extent.x * .5f, tag.min.y, parts, row.count, detailScale,
                                         ink(espPalette.badgeAccent), row.kitIcon, true);
            editPlacement("##moveDetails", esp_layout::Details, tag);
        }
    }
    // The preview already submitted one Dummy(available) at its start.
    // Submitting it again doubles the layout height and can trip ImGui.
    draw->PopClipRect();
}

// World scene has fixed image-space label anchors, measured from
// assets/esp-world-items.png (1774x887 transparent PNG).
// This is only the ESP menu preview; no gameplay/entity writes occur.
void DrawEspPreview(ImVec2 at, ImVec2 available) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float scale = ImGui::GetFontSize() / 13.f;
    const ImVec2 end(at.x + available.x, at.y + available.y);
    draw->PushClipRect(at, end, true);
    GradientPill(draw, at, end, 0, ImGui::GetColorU32(arctic_theme::Surface()),
                 ImGui::GetColorU32(arctic_theme::Panel()));
    const float grid = 24.f * scale;
    for (float x = at.x; x < end.x; x += grid)
        draw->AddLine(ImVec2(x, at.y), ImVec2(x, end.y),
                      ImGui::GetColorU32(arctic_theme::Translucent(arctic_theme::Border(), .35f)));
    for (float y = at.y; y < end.y; y += grid)
        draw->AddLine(ImVec2(at.x, y), ImVec2(end.x, y),
                      ImGui::GetColorU32(arctic_theme::Translucent(arctic_theme::Border(), .35f)));
    // Preserve the full weapons and bomb, trimming transparent margins.
    constexpr float cropX = 165.f, cropY = 220.f, cropW = 1410.f, cropH = 630.f;
    // WorldTag draws above its anchor. Reserve room for the taller icon tag
    // and shrink the artwork and its anchors together inside the preview.
    const float tagScale = std::min({scale, available.x / 220.f, available.y / 90.f});
    const float sidePadding = 12.f * tagScale;
    const float topPadding = 34.f * tagScale;
    const float imageHeight = available.y - topPadding - sidePadding;
    const float fit = std::min((available.x - 2.f * sidePadding) / cropW, imageHeight / cropH);
    const ImVec2 start(at.x + (available.x - cropW * fit) * .5f, at.y + topPadding + (imageHeight - cropH * fit) * .5f);
    const ImVec2 finish(start.x + cropW * fit, start.y + cropH * fit);
    const ImVec2 uv0(cropX / 1774.f, cropY / 887.f);
    const ImVec2 uv1((cropX + cropW) / 1774.f, (cropY + cropH) / 887.f);
    const ImTextureID scene = catalogue_images::GetESPPreview();
    if (!scene) {
        arctic_ui::Text(draw, ImVec2(at.x + 12 * scale, at.y + available.y * .36f),
                        ImGui::GetColorU32(arctic_theme::Text()), "World preview asset missing:");
        arctic_ui::Text(draw, ImVec2(at.x + 12 * scale, at.y + available.y * .36f + 18 * scale),
                        ImGui::GetColorU32(arctic_theme::Muted()), "assets/esp-world-items.png");
        draw->PopClipRect();
        return;
    }
    draw->AddImage(scene, start, finish, uv0, uv1, IM_COL32(218, 218, 218, 255));
    if (!espEnabled) {
        draw->PopClipRect();
        return;
    }
    const auto point = [&](float x, float y) {
        return ImVec2(start.x + (x - cropX) * fit, start.y + (y - cropY) * fit);
    };
    const auto color = [](const ImVec4& c) { return ImGui::ColorConvertFloat4ToU32(c); };
    ImFont* font = esp_style::LabelFont();
    const float fontSize = 12.f * tagScale;
    auto item = [&](const char* label, const char* itemName, float x, float y, int mode, ImU32 tint) {
        if (mode == 0)
            return;
        const ImVec2 anchor = point(x, y);
        esp_style::WorldTag(draw, font, fontSize, label, anchor.x, anchor.y, tint, mode, csgo_icons::font,
                            csgo_icons::Glyph(itemName), tagScale, ImGui::GetColorU32(arctic_theme::Accent()), true);
    };
    // The weapon toggle controls BOTH the AK-47 and the USP-S.
    if (espRight[0] && droppedWeaponLabelMode > 0 && espRange >= 8.f) {
        const ImU32 tint = color(espPalette.world[0]);
        item("AK-47", "ak47", 470, 337, droppedWeaponLabelMode, tint);
        item("USP-S", "usp silencer", 1359.5f, 373, droppedWeaponLabelMode, tint);
    }
    // The dropped-bomb toggle controls C4 independently.
    if (espDetails[3] && droppedBombLabelMode > 0 && espRange >= 6.f)
        item("C4", "c4", 942, 452, droppedBombLabelMode, color(espPalette.details[3]));
    // Existing World extras still preview their current settings.
    if (espDetails[1])
        DrawTrajectoryPreview(draw, at, available, color(espPalette.details[1]), scale);
    draw->PopClipRect();
}

} // namespace

// Menu API
namespace base_ui {

struct PanelHeightSample {
    float accepted = 0.f;
    float pending = 0.f;
    int samples = 0;
    int lastFrame = -1;
};
static std::map<std::string, PanelHeightSample> naturalPanelHeights;

static void MenuStackProbe(const char* tag) {
    const int now = ImGui::GetCurrentContext()->CurrentWindowStack.Size;
    if (FILE* f = std::fopen("C:/Users/Owner/Documents/Cheating/menu_stack.log", "a")) {
        std::fprintf(f, "%s now=%d\n", tag, now);
        std::fclose(f);
    }
}

bool CustomHudEnabled() { return customHud; }

void Reset() {
    activeTab = 0;
    ResetValues();
}

// Title
void SetTitle(const char* title, const char* subtitle) {
    menuTitle = title ? title : "CS2";
    menuSubtitle = subtitle ? subtitle : "EXTERNAL";
}

void SetTitleFont(ImFont* font) {
    gTitleFont = font;
    arctic_ui::headingFont = font;
}

void SetCharacterRotationFrames(const ImTextureID* frames, int count) {
    characterRotationFrames.fill(ImTextureID{});
    characterRotationEnabled = false;
    if (!frames || count != 36)
        return;
    for (int i = 0; i < 36; ++i) {
        if (!frames[i])
            return; // Keep the front view until every angle is ready.
        characterRotationFrames[i] = frames[i];
    }
    characterRotationEnabled = true;
}

// Base menu
void Configure() {
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = arctic_presentation::WindowRadius;
    style.ChildRounding = arctic_presentation::PanelRadius;
    style.FrameRounding = arctic_presentation::ControlRadius;
    style.ChildBorderSize = arctic_presentation::BorderWidth;
    style.WindowBorderSize = 0.f;
    style.FrameBorderSize = 0.f;
    style.WindowPadding = ImVec2(0.f, 0.f);
    style.Colors[ImGuiCol_Text] = arctic_theme::Text();
    style.Colors[ImGuiCol_TextDisabled] = arctic_theme::Muted();
    style.Colors[ImGuiCol_WindowBg] = arctic_theme::Surface();
    style.Colors[ImGuiCol_Button] = arctic_theme::Button();
    style.Colors[ImGuiCol_ButtonHovered] = arctic_theme::Tone(arctic_theme::Button(),1.2f);
    style.Colors[ImGuiCol_ButtonActive] = arctic_theme::Tone(arctic_theme::Button(),1.4f);
    style.Colors[ImGuiCol_FrameBg] = arctic_theme::Input();
    style.Colors[ImGuiCol_FrameBgHovered] = arctic_theme::Tone(arctic_theme::Input(),1.2f);
    style.Colors[ImGuiCol_FrameBgActive] = arctic_theme::Tone(arctic_theme::Input(),1.4f);
    style.Colors[ImGuiCol_PopupBg] = arctic_theme::Panel();
    style.Colors[ImGuiCol_Separator] = arctic_theme::Rgb(arctic_presentation::Divider);
    style.Colors[ImGuiCol_CheckMark] = arctic_theme::Accent();
    style.Colors[ImGuiCol_SliderGrab] = arctic_theme::Accent();
}

int GetWeaponLabelMode() {
    return weaponLabelMode;
}
int GetWorldLabelMode(int kind) {
    switch (kind) {
    case 0:
        return espRight[0] ? std::max(1, droppedWeaponLabelMode) : 0;
    case 3:
        return espDetails[3] ? std::max(1, droppedBombLabelMode) : 0;
    default:
        return 0;
    }
}

// Visuals > World.
bool SpectatorListEnabled() {
    return espDetails[4];
}
bool WeaponScoreboardEnabled() {
    return miscWeaponScoreboard;
}
bool GrenadePredictionEnabled() {
    return espEnabled && espDetails[1];
}
LiveGrenadeStyle GetLiveGrenadeStyle() {
    return {grenadePathThickness, grenadeBounceMarkers, grenadeEndpoint, grenadeFlightTime, grenadePathGlow};
}
ImU32 GrenadePredictionColour() {
    return ImGui::ColorConvertFloat4ToU32(espPalette.details[1]);
}

LiveEspSettings GetLiveEspSettings() {
    return {espEnabled,
            espLeft[0],
            espLeft[1],
            espLeft[2],
            espExtras[4],
            espLeft[3],
            ImGui::ColorConvertFloat4ToU32(espLeft[3] ? espPalette.box3d : espPalette.box),
            ImGui::ColorConvertFloat4ToU32(espPalette.name),
            ImGui::ColorConvertFloat4ToU32(espPalette.health),
            espExtras[0],
            espExtras[3],
            espRange,
            ImGui::ColorConvertFloat4ToU32(espPalette.snap),
            ImGui::ColorConvertFloat4ToU32(espPalette.distance),
            espRight[0],
            ImGui::ColorConvertFloat4ToU32(espPalette.world[0]),
            espExtras[2],
            espDetails[2],
            false,
            espRight[2],
            espDetails[3],
            ImGui::ColorConvertFloat4ToU32(espPalette.weapon),
            ImGui::ColorConvertFloat4ToU32(espPalette.details[2]),
            ImGui::ColorConvertFloat4ToU32(espPalette.world[1]),
            ImGui::ColorConvertFloat4ToU32(espPalette.world[2]),
            ImGui::ColorConvertFloat4ToU32(espPalette.details[3]),
            nativeRadarEnabled,
            ImGui::ColorConvertFloat4ToU32(espPalette.details[0]),
            espExperimentalTint,
            ImGui::ColorConvertFloat4ToU32(espTintColour),
            espExtras[1],
            ImGui::ColorConvertFloat4ToU32(espPalette.skeleton),
            espBoxFill,
            ImGui::ColorConvertFloat4ToU32(espBoxFillColour),
            espPlayerStatus,
            ImGui::ColorConvertFloat4ToU32(espPlayerStatusColour),
            ImGui::ColorConvertFloat4ToU32(espArmorColour),
            espArmorBar,
            espBoxStyle,
            espBarStyle,
            espSnapStyle,
            espBarValues,
            espHeadCircle,
            ImGui::ColorConvertFloat4ToU32(espHeadCircleColour),
            espHeadCircleSize,
            espLayout,
            ImGui::ColorConvertFloat4ToU32(espPalette.nameBackground),
            ImGui::ColorConvertFloat4ToU32(espPalette.weaponBackground),
            ImGui::ColorConvertFloat4ToU32(espPalette.distanceBackground),
            ImGui::ColorConvertFloat4ToU32(espPalette.kitBackground),
            ImGui::ColorConvertFloat4ToU32(espPalette.droppedWeaponBackground),
            ImGui::ColorConvertFloat4ToU32(espPalette.bombBackground),
            espSnapOrigin,
            espBoxThickness,
            espHealthBoxColour,
            espBoxGlow,
            espSkeletonJoints,
            espBoxGlowStrength,
            espOffscreenArrows,
            espOffscreenDistance,
            espOffscreenArrowSize,
            ImGui::ColorConvertFloat4ToU32(espPalette.offscreen),
            espSkeletonThickness,
            espViewDirection,
            espAmmoCount,
            espViewDirectionLength,
            ImGui::ColorConvertFloat4ToU32(espViewDirectionColour),
            espStatusScoped,
            espStatusDefusing,
            espStatusReloading,
            espStatusFlashed,
            ImGui::ColorConvertFloat4ToU32(espPalette.joints),
            ImGui::ColorConvertFloat4ToU32(espPalette.nameAccent),
            ImGui::ColorConvertFloat4ToU32(espPalette.badgeAccent),
            espArmorBarStyle,
            espArmorBarValues};
}

LiveMiscSettings GetLiveMiscSettings() {
    return {miscFeatures[2],
            miscFeatures[4],
            miscLogEvents[0],
            miscLogEvents[2],
            miscUntrustedMode && miscMovement[0],
            miscFovEnabled,
            miscThirdPerson,
            miscCameraFov,
            miscHitSoundFile,
            miscHitSoundVolume,
            miscFeatures[7],
            miscUntrustedMode && miscMovement[1],
            miscCrosshair,
            miscSpeedCounter,
            miscSpeedGraph,
            miscBrowserRadar,
            miscPreserveKillfeed,
            miscDynamicLight,
            miscCrosshairSize,
            miscCrosshairThickness,
            ImGui::ColorConvertFloat4ToU32(miscCrosshairColour)};
}

LiveChamsSettings GetLiveChamsSettings() {
    return {espEnabled ? chamsMode : 0,
            chamsInView,
            chamsBehindWalls,
            ImGui::ColorConvertFloat4ToU32(chamsVisible),
            ImGui::ColorConvertFloat4ToU32(chamsOccluded),
            ImGui::ColorConvertFloat4ToU32(chamsVisibleGlow),
            ImGui::ColorConvertFloat4ToU32(chamsHiddenGlow)};
}

void Render(bool* visible, bool* stopRequested) {
    if (!visible || !*visible || !stopRequested) {
        arctic_ui::CloseAccordions();
        player_list::SetPageVisible(false);
        return;
    }
    if (arctic_ui::BeginAccordionFrame()) {
        searchHighlightUntil = 0.0;
        searchPopupPending = false;
    }
    // File operations and theme resets run at the beginning of the next
    // frame, after the config popup and all its ImGui stacks have ended.
    struct QuickConfigRequests {
        std::string load;
        std::string save;
    };
    auto& quickRequests = arctic::lazyStatic<QuickConfigRequests>();
    auto& queuedQuickLoad = quickRequests.load;
    auto& queuedQuickSave = quickRequests.save;
    static bool queuedQuickSaveRequested = false;
    static bool queuedQuickReset = false;
    static bool quickConfigFailed = false;
    InitializeConfigs();
    ProcessPendingConfigAction();
    if (queuedQuickReset) {
        queuedQuickReset = false;
        ResetValues();
        quickConfigFailed = false;
    }
    if (queuedQuickSaveRequested) {
        queuedQuickSaveRequested = false;
        const std::string requested = queuedQuickSave;
        queuedQuickSave.clear();
        quickConfigFailed = !SaveConfig(requested);
    }
    if (!queuedQuickLoad.empty()) {
        const std::string requested = queuedQuickLoad;
        queuedQuickLoad.clear();
        quickConfigFailed = !LoadConfig(requested);
    }
    player_list::SetPageVisible(activeTab == 6);
    SyncLegacyWorldLabels();
    const int accentEffect = appearance::options.accentEffect;
    appearance::options = appearance::SurfaceOnly(appearance::options);
    appearance::options.accentEffect = accentEffect;
    arctic_theme::rgbEnabled = accentEffect == 2;
    arctic_ui::animationsEnabled = settingsLeft[0];
    arctic_theme::Scope themeScope;
    static bool selectedInitialPage = false;
    if (!selectedInitialPage) {
        const auto page = arctic_environment::Read("ARCTIC_PAGE");
        if (!page)
            activeTab = 0;
        if (page) {
            const char* pages[] = {"aimbot", "esp", "skins", "misc", "settings", "world", "players"};
            for (int i = 0; i < IM_ARRAYSIZE(pages); ++i)
                if (*page == pages[i])
                    activeTab = i;
            if (*page == "legit")
                activeTab = 0;
            if (*page == "view" || *page == "effects") {
                activeTab = 1;
                visualSubtab = *page == "view" ? arctic_sidebar::View : arctic_sidebar::Effects;
                sidebar.selected[1] = visualSubtab;
            }
            if (*page == "appearance") {
                activeTab = 4;
                sidebar.selected[4] = 0;
            }
        }
        if (arctic_environment::Read("ARCTIC_CAPTURE")) {
            if (arctic_environment::Read("ARCTIC_ESP_SAMPLE")) {
                espEnabled = true;
                espLeft[0] = espLeft[1] = espLeft[2] = true;
                espRight[0] = true;
                espRight[1] = false;
                espDetails[3] = true;
                droppedWeaponLabelMode = droppedBombLabelMode = 2;
                espExtras[2] = espExtras[3] = true;
                weaponLabelMode = 2;
            }
            const auto effect = arctic_environment::Read("ARCTIC_CHAMS");
            if (effect)
                chamsMode = *effect == "flat"       ? 1
                            : *effect == "glow"     ? 3
                            : *effect == "metallic" ? 5
                            : *effect == "matte"    ? 6
                            : *effect == "outlines" ? 8
                                                    : 0;
            chamsBehindWalls = arctic_environment::Read("ARCTIC_OCCLUDED").has_value();
        }
        if (const auto initialSearch = arctic_environment::Read("ARCTIC_SEARCH"))
            std::snprintf(menuSearchQuery, sizeof(menuSearchQuery), "%s", initialSearch->c_str());
        if (activeTab == 5 && visualSubtab == 0)
            visualSubtab = 1;
        selectedInitialPage = true;
    }

    if (const auto page = arctic_environment::Read("ARCTIC_PAGE"); page && arctic_environment::Read("ARCTIC_CAPTURE")) {
        activeTab = page == "skins" ? 2 : (page == "world" ? 5 : 1);
        if (activeTab == 5)
            visualSubtab = 1;
    }
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    if (display.x <= 0 || display.y <= 0)
        return;
    constexpr float bodyWidth = 1140.f, bodyHeight = 832.f, dockOffset = 96.f;
    constexpr float frameInset = 2 * ui::CARD_PAD / ui::MENU_SCALE;
    constexpr float previewExtensionWidth = 315.f;
    static bool characterPreviewOpen = arctic_environment::Read("ARCTIC_CAPTURE").has_value() &&
                                       arctic_environment::Read("ARCTIC_CHARACTER_PREVIEW").has_value();
    // Preview is an additional right-hand column. The original feature cards
    // retain their full width, and the window shrinks on closing Preview.
    const bool inlinePreviewOpen = characterPreviewOpen && activeTab == 1 && menuSearchQuery[0] == 0;
    static bool aimMovementOpen = false;
    if (activeTab != 0 || menuSearchQuery[0])
        aimMovementOpen = false;
    const bool inlineAimMovementOpen = aimMovementOpen && activeTab == 0;
    const float frameWidth = bodyWidth + ((inlinePreviewOpen || inlineAimMovementOpen) ? previewExtensionWidth : 0.f);
    const float referenceScale = .75f * appearance::UiScale();
    const float scale = std::max(.1f, std::min({referenceScale, (display.x - 20.f) / (frameWidth + dockOffset),
                                                (display.y - 20.f) / bodyHeight}));
    arctic_controls::SetScale(scale, 1.f, appearance::options.fontScale);
    arctic_controls::compactRows = false; // Use Visuals row pitch and padding on every page.
    const float cardGap = arctic_controls::LayoutGrid(ui::CARD_GUTTER) / scale;
    const ImVec2 menuSize(frameWidth * scale, bodyHeight * scale);
    ImGui::SetNextWindowSize(ImVec2(menuSize.x + dockOffset * scale, menuSize.y), ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImVec2(std::clamp((display.x - menuSize.x) * .5f - dockOffset * scale, 0.f,
                                              std::max(0.f, display.x - (frameWidth + dockOffset) * scale)),
                                   (display.y - menuSize.y) * .5f),
                            ImGuiCond_Appearing);
    // Retain scroll ranges for mouse wheel, keyboard navigation and list scrolling.
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse;
    if (ImGui::Begin("##ArcticPreview", nullptr, flags)) {
            MenuStackProbe("win-open");
        ImVec2 position = ImGui::GetWindowPos();
        const float hostMaxX = std::max(0.f, display.x - (frameWidth + dockOffset) * scale);
        ImGui::SetWindowPos(ImVec2(std::clamp(position.x, 0.f, hostMaxX),
                                   std::clamp(position.y, 0.f, std::max(0.f, display.y - menuSize.y))));
        const ImVec2 host = ImGui::GetWindowPos();
        const ImVec2 origin(host.x + dockOffset * scale, host.y);
        ImDrawList* draw = ImGui::GetWindowDrawList();
        auto p = [&](float x, float y) { return ImVec2(origin.x + x * scale, origin.y + y * scale); };
        auto box = [&](float x, float y, float w, float h, ImU32 colour, float radius = 0.f) {
            draw->AddRectFilled(p(x, y), p(x + w, y + h), colour, appearance::Round(radius) * scale);
        };
        auto text = [&](float x, float y, const char* value, float size, ImU32 colour) {
            arctic_ui::Text(draw, ImGui::GetFont(), appearance::Font(size) * scale, p(x, y), colour, value);
        };
        auto button = [&](const char* id, float x, float y, float w, float h) {
            ImGui::SetCursorScreenPos(p(x, y));
            return ImGui::InvisibleButton(id, ImVec2(w * scale, h * scale), ImGuiButtonFlags_EnableNav);
        };
        const ImU32 border = ImGui::GetColorU32(arctic_theme::Border());
        // Pixel-aligned, opaque rounded canvas eliminates blurred seams at
        // 75% menu scale. Header and frame share the same corner radius.
        const auto pixelSnap = [](float value) { return std::floor(value + 0.5f); };
        const ImVec2 rawMin = p(-dockOffset, 0), rawMax = p(frameWidth, bodyHeight);
        const ImVec2 frameMin(pixelSnap(rawMin.x), pixelSnap(rawMin.y));
        const ImVec2 frameMax(pixelSnap(rawMax.x), pixelSnap(rawMax.y));
        const float frameRadius = appearance::Round(arctic_presentation::WindowRadius) * scale;
        // Keep the canvas opaque at full opacity; the appearance slider controls transparency.
        draw->AddRectFilled(
            frameMin, frameMax,
            ImGui::GetColorU32(arctic_theme::Translucent(arctic_theme::Surface(), appearance::options.opacity)),
            frameRadius);
        // Subtle horizontal charcoal gradient, retaining the rounded top corners
        // and the existing opacity and accent-line behaviour.
        const ImVec2 headerMax(frameMax.x, pixelSnap(p(0, 76).y));
        const ImU32 headerGradientLeft = ImGui::GetColorU32(arctic_theme::Tone(
            arctic_theme::Header(), 1.35f, appearance::options.opacity));
        const ImU32 headerGradientRight = ImGui::GetColorU32(arctic_theme::Tone(
            arctic_theme::Header(), .85f, appearance::options.opacity));
        const int headerVertexStart = draw->VtxBuffer.Size;
        draw->AddRectFilled(frameMin, headerMax, headerGradientLeft, frameRadius, ImDrawFlags_RoundCornersTop);
        ImGui::ShadeVertsLinearColorGradientKeepAlpha(draw, headerVertexStart, draw->VtxBuffer.Size,
            frameMin, ImVec2(headerMax.x, frameMin.y), headerGradientLeft, headerGradientRight);
        draw->AddRect({frameMin.x + .5f, frameMin.y + .5f}, {frameMax.x - .5f, frameMax.y - .5f}, border,
                      std::max(0.f, frameRadius - .5f), 0, 1.f);
        arctic_theme::Background(draw, p(1, 77), p(frameWidth - 1, 773), scale);
        arctic_theme::AccentLine(draw, p(1 - dockOffset, 76), p(frameWidth - 1, 76), ImGui::GetColorU32(arctic_theme::Accent()),
                                 scale, arctic_theme::rgbEnabled);
        draw->AddLine(p(1, 774), p(frameWidth - 1, 774), border, scale);
        const char* pageStatus = espEnabled ? "ESP Enabled" : "ESP Disabled";
        const ImU32 statusColour = espEnabled ? ImGui::GetColorU32(arctic_theme::Accent()) : ThemeMuted();
        const float statusWidth = ImGui::GetFont()->CalcTextSizeA(12 * scale, 10000.f, 0, pageStatus).x / scale;
        const ImVec2 statusAt = p(frameWidth - 32 - statusWidth, 800);
        draw->AddCircleFilled({statusAt.x - 16 * scale, statusAt.y + 7 * scale}, 3 * scale, statusColour);
        arctic_ui::Text(draw, ImGui::GetFont(), 12 * scale, statusAt, statusColour, pageStatus);
        ImFont* titleFont = gTitleFont ? gTitleFont : ImGui::GetFont();
        const float brandFontSize = 28.f * scale;
        const ImVec2 brandExtent = titleFont->CalcTextSizeA(brandFontSize, FLT_MAX, 0.f, "ARCTIC");
        const float internalFontSize = 16.f * scale;
        const auto internalExtent = ImGui::GetFont()->CalcTextSizeA(internalFontSize, FLT_MAX, 0.f, "INTERNAL");
        const float groupLeft = p(32 - dockOffset, 0).x;
        const float brandMidY = p(0, 38).y;
        arctic_ui::Text(draw, titleFont, brandFontSize, {groupLeft, brandMidY - brandExtent.y * .5f}, ThemeText(),
                        "ARCTIC");
        const float dividerX = groupLeft + brandExtent.x + 14.f * scale;
        draw->AddLine({dividerX, brandMidY - 12.f * scale}, {dividerX, brandMidY + 12.f * scale},
                      ImGui::GetColorU32(arctic_theme::Accent()), std::max(1.f, scale));
        arctic_ui::Text(draw, ImGui::GetFont(), internalFontSize,
                        {dividerX + 12.f * scale, brandMidY - internalExtent.y * .5f},
                        ImGui::GetColorU32(arctic_theme::Accent()), "INTERNAL");
        button("##dragHeader", 4 - dockOffset, 4, 566 + dockOffset, 62);
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
            const ImVec2 delta = ImGui::GetIO().MouseDelta;
            ImGui::SetWindowPos(ImVec2(host.x + delta.x, host.y + delta.y));
        }
        ImGui::PushFont(ImGui::GetFont(), arctic_controls::BodyFontSize());
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, appearance::Round(5.f) * scale);
        ImGui::PushStyleVar(ImGuiStyleVar_SelectableRounding, appearance::Round(7.f) * scale);
        ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, appearance::Round(4.f) * scale);
        ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, appearance::Round(4.f) * scale);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8 * arctic_controls::scale, 6 * arctic_controls::scale));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
                            arctic_controls::BodySpacing(appearance::Density()));
        auto& settingsSearch = menuSearchQuery;
        ImGui::PushFont(ImGui::GetFont(), 14.f * scale);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, appearance::Round(8.f) * scale);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(40 * scale, 14 * scale));
        const float headerActionWidth = 44.f*scale;
        const float headerActionGap = 8.f*scale;
        ImGui::SetCursorScreenPos(p(590, 16));
        ImGui::SetNextItemWidth(std::max(1.f,(frameWidth - 590.f - frameInset) * scale-headerActionWidth-headerActionGap));
        if (!capturingAimKey && !capturingTriggerKey && (ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeySuper) &&
            ImGui::IsKeyPressed(ImGuiKey_K, false))
            ImGui::SetKeyboardFocusHere();
        // InputText returns an edit event on each keystroke. Do not use
        // EnterReturnsTrue: that delays the normal change notification
        // and makes the global search appear non-responsive.
        const bool searchEdited = ImGui::InputTextWithHint("##settingsSearch", "Search all ARCTIC features...",
                                                           settingsSearch, sizeof(settingsSearch));
        const ImVec2 searchMin = ImGui::GetItemRectMin();
        const ImVec2 searchMax = ImGui::GetItemRectMax();
        const bool searchFocused = ImGui::IsItemActive();
        const bool submitSearch = searchFocused && ImGui::IsKeyPressed(ImGuiKey_Enter, false);
        if (settingsSearch[0] && searchFocused && ImGui::IsKeyPressed(ImGuiKey_Escape, false))
            settingsSearch[0] = 0;
        draw->AddCircle(p(610, 32), 6.f * scale, ThemeMuted(), 32, 1.6f * scale);
        draw->AddLine(p(614.5f, 36.5f), p(619, 41), ThemeMuted(), 1.6f * scale);
        // Header power affordance: detaches: unloads the module.
        const ImVec2 powerAt(searchMax.x+headerActionGap, searchMin.y);
        const ImVec2 powerSize(headerActionWidth, searchMax.y-searchMin.y);
        const ImVec2 powerEnd(powerAt.x+powerSize.x,powerAt.y+powerSize.y);
        ImGui::SetCursorScreenPos(powerAt);
        const bool powerPressed = ImGui::InvisibleButton("##headerPower",powerSize,ImGuiButtonFlags_EnableNav);
        const bool powerHovered = ImGui::IsItemHovered();
        const bool powerFocused = ImGui::IsItemFocused();
        const float powerRound = appearance::Round(8.f)*scale;
        const auto powerAccent = arctic_theme::Accent();
        draw->AddRectFilled(powerAt,powerEnd,ImGui::GetColorU32(powerHovered ?
            arctic_theme::Translucent(powerAccent,.14f) : arctic_theme::Button()),powerRound);
        draw->AddRect(powerAt,powerEnd,ImGui::GetColorU32((powerHovered||powerFocused) ?
            powerAccent : arctic_theme::Border()),powerRound);
        const ImVec2 powerCenter((powerAt.x+powerEnd.x)*.5f,(powerAt.y+powerEnd.y)*.5f);
        const ImU32 powerInk = ImGui::GetColorU32(powerAccent);
        draw->PathArcTo(powerCenter,9.f*scale,-.90f,4.04f,28);
        draw->PathStroke(powerInk,0,1.8f*scale);
        draw->AddLine({powerCenter.x,powerCenter.y-11.f*scale},
                      {powerCenter.x,powerCenter.y-2.f*scale},powerInk,1.8f*scale);
        if (powerPressed) ImGui::OpenPopup("##headerPowerConfirm");
        ImGui::PopStyleVar(2);
        ImGui::PopFont();
        ImGui::SetNextWindowPos({powerEnd.x,powerEnd.y+8.f*scale},ImGuiCond_Appearing,{1.f,0.f});
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding,appearance::Round(9.f)*scale);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{12.f*scale,12.f*scale});
        ImGui::PushStyleColor(ImGuiCol_PopupBg,arctic_theme::Header());
        ImGui::PushStyleColor(ImGuiCol_Border,arctic_theme::Border());
        if (MenuStackProbe("pre-headerpower"); ImGui::BeginPopup("##headerPowerConfirm",ImGuiWindowFlags_AlwaysAutoResize)) {
#ifdef _WIN32
            ImGui::TextUnformatted("Detach cheat?");
            ImGui::TextDisabled("Unloads the cheat until you re-inject.");
#else
            ImGui::TextUnformatted("Hide menu?");
            ImGui::TextDisabled("Use Show Menu to reopen the preview.");
#endif
            ImGui::Spacing();
            if (ImGui::Button("Cancel",{100.f*scale,30.f*scale})) ImGui::CloseCurrentPopup();
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button,powerAccent);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered,arctic_theme::HoverAccent());
#ifdef _WIN32
            const char* powerAction = "Detach";
#else
            const char* powerAction = "Hide menu";
#endif
            if (ImGui::Button(powerAction,{100.f*scale,30.f*scale})) {
                *visible = false;
                ImGui::CloseCurrentPopup();
#ifdef _WIN32
                ArcticStop();
#endif
            }
            ImGui::PopStyleColor(2);
            ImGui::EndPopup();
        }
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(2);
        auto matches = [&](const char* value) {
            std::string label = value, query = settingsSearch;
            std::transform(label.begin(), label.end(), label.begin(),
                           [](unsigned char c) { return char(std::tolower(c)); });
            std::transform(query.begin(), query.end(), query.begin(),
                           [](unsigned char c) { return char(std::tolower(c)); });
            return query.empty() || label.find(query) != std::string::npos;
        };
        auto& cachedSearch = arctic::lazyStatic<std::string>();
        auto& searchResponse = arctic::lazyStatic<MenuSearchResponse>();
        if (searchEdited || cachedSearch != settingsSearch) {
            cachedSearch = settingsSearch;
            searchResponse = SearchEntireMenu(cachedSearch);
        }
#if defined(ARCTIC_STANDALONE_PREVIEW) && !defined(_WIN32)
        static int profileSection = -1;
        const auto openProfile = [&](int section) {
            profileSection = section;
            activeTab = 4;
            settingsSearch[0] = 0;
            searchRevealTab = -1;
            searchNeedsScroll = false;
            searchPopupPending = false;
        };
        if (ImGui::GetFrameCount() == 1) {
            const auto section = arctic_environment::Read("ARCTIC_PREVIEW_PROFILE");
            if (section == "appearance" || section == "config")
                openProfile(section == "config" ? 1 : 0);
        }
#endif
        if (submitSearch && !searchResponse.results.empty()) {
#if defined(ARCTIC_STANDALONE_PREVIEW) && !defined(_WIN32)
            profileSection = -1;
#endif
            NavigateSearchResult(searchResponse.results.front());
            cachedSearch.clear();
        }
        auto reveal = [&](const char* title) {
            if (activeTab != searchRevealTab || searchRevealLabel != title || ImGui::GetTime() > searchHighlightUntil)
                return;
            if (searchNeedsScroll) {
                ImGui::SetScrollHereY(.35f);
                searchNeedsScroll = false;
            }
            const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddRect(
                ImVec2(min.x - 3 * scale, min.y - 2 * scale), ImVec2(max.x + 3 * scale, max.y + 2 * scale),
                ImGui::GetColorU32(arctic_theme::HoverAccent()), appearance::Round(4.f) * scale, 0, scale);
        };
        // Opening a search result can reveal settings nested inside a
        // popup. Open it in the same ID stack as its normal button.
        auto openSearchedPopup = [&](const char* popup, std::initializer_list<const char*> labels) {
            if (!searchPopupPending || searchRevealTab != activeTab || ImGui::GetTime() > searchHighlightUntil)
                return;
            for (const char* label : labels) {
                if (searchRevealLabel == label) {
                    ImGui::OpenPopup(popup);
                    searchPopupPending = false;
                    return;
                }
            }
        };
        auto icon = [&](int index, ImVec2 centre, ImU32 colour, float factor) {
            const float scale = factor * (menuSize.y / bodyHeight);
            auto q = [&](float x, float y) { return ImVec2(centre.x + x * scale, centre.y + y * scale); };
            auto line = [&](float ax, float ay, float bx, float by) {
                draw->AddLine(q(ax, ay), q(bx, by), colour, 1.7f * scale);
            };
            if (index == 0) {
                draw->AddCircle(centre, 8 * scale, colour, 32, 1.7f * scale);
                draw->AddCircleFilled(centre, 1.5f * scale, colour);
                line(-12, 0, -5, 0);
                line(5, 0, 12, 0);
                line(0, -12, 0, -5);
                line(0, 5, 0, 12);
            } else if (index == 1) {
                draw->AddBezierCubic(q(-12, 0), q(-5, -10), q(5, -10), q(12, 0), colour, 1.7f * scale);
                draw->AddBezierCubic(q(-12, 0), q(-5, 10), q(5, 10), q(12, 0), colour, 1.7f * scale);
                draw->AddCircle(centre, 4 * scale, colour, 24, 1.7f * scale);
            } else if (index == 5) {
                // World icon: globe (no extra icon fonts or assets).
                draw->AddCircle(centre, 10 * scale, colour, 32, 1.7f * scale);
                draw->AddBezierCubic(q(0, -10), q(-6, -4), q(-6, 4), q(0, 10), colour, 1.5f * scale);
                draw->AddBezierCubic(q(0, -10), q(6, -4), q(6, 4), q(0, 10), colour, 1.5f * scale);
                line(-10, 0, 10, 0);
                draw->AddBezierCubic(q(-8, -5), q(-2, -2), q(2, -2), q(8, -5), colour, 1.2f * scale);
                draw->AddBezierCubic(q(-8, 5), q(-2, 2), q(2, 2), q(8, 5), colour, 1.2f * scale);
            } else if (index == 2) {
                const char knife[] = {csgo_icons::Glyph("knife"), '\0'};
                if (csgo_icons::font) {
                    const float size = 24.f * scale;
                    const ImVec2 extent = csgo_icons::font->CalcTextSizeA(size, 10000.f, 0.f, knife);
                    arctic_ui::Text(draw, csgo_icons::font, size,
                                    ImVec2(centre.x - extent.x * .5f, centre.y - extent.y * .5f), colour, knife);
                } else {
                    draw->AddBezierCubic(q(-10,-10),q(-4,-5),q(-8,1),q(8,3),colour,1.7f*scale);
                    line(-10,-10,1,-3); line(1,-3,8,3); line(-2,1,3,10);
                }
            } else if (index == 3) {
                for (int n = 0; n < 4; ++n) {
                    const float x = static_cast<float>(n % 2) * 11.f;
                    const float y = static_cast<float>(n / 2) * 11.f;
                    draw->AddRect(q(x - 9.f, y - 9.f), q(x - 2.f, y - 2.f), colour, 1.5f * scale, 0, 1.7f * scale);
                }
            } else if (index == 7) {
                for (int y : {-4, 0, 4}) {
                    line(-9, y, 0, y + 4);
                    line(0, y + 4, 9, y);
                }
            } else if (index == 8) {
                line(0, -9, 0, 9);
                line(-9, 0, 9, 0);
                line(-5, -5, 5, 5);
                line(-5, 5, 5, -5);
            } else if (index == 9) {
                for (int x : {-7, 0, 7})
                    draw->AddCircleFilled(q(x, 0), 1.8f * scale, colour);
            } else if (index == 6) {
                draw->AddCircle(q(0, -5), 4 * scale, colour, 24, 1.7f * scale);
                draw->AddBezierCubic(q(-9, 9), q(-9, 0), q(9, 0), q(9, 9), colour, 1.7f * scale);
            } else {
                line(-10, -7, 10, -7);
                line(-10, 0, 10, 0);
                line(-10, 7, 10, 7);
                draw->AddCircleFilled(q(-3, -7), 2.6f * scale, colour);
                draw->AddCircleFilled(q(4, 0), 2.6f * scale, colour);
                draw->AddCircleFilled(q(-4, 7), 2.6f * scale, colour);
            }
        };
        // Navigation is part of the menu canvas, below the full-width header.
        {
            constexpr float tile = 52.f, pitch = 62.f, firstTileY = 100.f;
            constexpr int dockCount = 6;
            draw->AddLine(p(0,77),p(0,bodyHeight-1),border,scale);
            // World is a Visuals subtab, not a redundant main navigation page.
            constexpr int pages[] = {0, 1, 2, 3, 6, 4};
            constexpr int glyphs[] = {0, 1, 2, 3, 6, 4};
            constexpr const char* names[] = {"Legit", "Visuals", "Skins", "Misc", "Player List", "Feature Library"};
            for (int i = 0; i < dockCount; ++i) {
                ImGui::PushID(i);
                const float y = firstTileY + i * pitch;
                const ImVec2 a = p(-dockOffset*.5f - tile*.5f, y), b = p(-dockOffset*.5f + tile*.5f, y + tile);
                ImGui::SetCursorScreenPos(a);
                const bool clicked =
                    ImGui::InvisibleButton("##dock", {b.x - a.x, b.y - a.y}, ImGuiButtonFlags_EnableNav);
                const bool hovered = ImGui::IsItemHovered();
                const bool selected = (activeTab == pages[i] || (pages[i] == 1 && activeTab == 5))
#if defined(ARCTIC_STANDALONE_PREVIEW) && !defined(_WIN32)
                                      && profileSection < 0
#endif
                    ;
                const float blend = arctic_sidebar::Transition(ImGui::GetID("dockBlend"),
                                                               selected  ? 1.f
                                                               : hovered ? .2f
                                                                         : 0.f,
                                                               settingsLeft[0]);
                if (blend > .001f) {
                    arctic_ui::SelectionGlow(draw, a, b, scale, .65f * blend);
                    draw->AddRectFilled(a, b,
                                        ImGui::GetColorU32(arctic_theme::Tone(arctic_theme::Accent(), .2f, blend)),
                                        appearance::Round(8) * scale);
                    draw->AddRect(a, b, ImGui::GetColorU32(arctic_theme::Tone(arctic_theme::Accent(), 1.f, blend)),
                                  appearance::Round(8) * scale);
                }
                const float zoom = arctic_sidebar::Transition(ImGui::GetID("iconZoom"), selected || hovered ? 1.f : 0.f,
                                                              settingsLeft[0]);
                icon(glyphs[i], {(a.x + b.x) * .5f, (a.y + b.y) * .5f},
                     ImGui::GetColorU32(selected ? arctic_theme::Text() : arctic_theme::Muted()), .95f + .08f * zoom);
                if (clicked) {
#if defined(ARCTIC_STANDALONE_PREVIEW) && !defined(_WIN32)
                    profileSection = -1;
#endif
                    activeTab = pages[i];
                    if (activeTab == 1) {
                        visualSubtab = 0;
                        sidebar.selected[1] = arctic_sidebar::Players;
                    }
                    if (activeTab != 1 && activeTab < 7)
                        sidebar.adopt(activeTab);
                    settingsSearch[0] = 0;
                    capturingAimKey = false;
                    capturingTriggerKey = false;
                    searchRevealTab = -1;
                    searchPopupPending = false;
                }
                ImGui::PopID();
            }
            // Account tile and cosmetic profile settings.
            const float avatarY = bodyHeight - tile - 14.f;
            const ImVec2 avatarTileMin = p(-dockOffset*.5f - tile*.5f, avatarY);
            const ImVec2 avatarTileMax = p(-dockOffset*.5f + tile*.5f, avatarY + tile);
            const ImVec2 avatarCenter = p(-dockOffset*.5f, avatarY + tile*.5f);
            ImGui::SetCursorScreenPos(avatarTileMin);
            if (ImGui::InvisibleButton("##profileAvatarTile", {tile*scale, tile*scale}, ImGuiButtonFlags_EnableNav))
                ImGui::OpenPopup("##profileSettings");
            const bool profileHovered = ImGui::IsItemHovered();
            const bool profileOpen = ImGui::IsPopupOpen("##profileSettings");
            const float avatarRadius = 19.f * scale;
            const ImVec2 avatarMin(avatarCenter.x - avatarRadius, avatarCenter.y - avatarRadius);
            const ImVec2 avatarMax(avatarCenter.x + avatarRadius, avatarCenter.y + avatarRadius);
            draw->AddRectFilled(avatarTileMin, avatarTileMax, ImGui::GetColorU32(arctic_theme::Header()),
                                appearance::Round(8.f) * scale);
            draw->AddRect(avatarTileMin, avatarTileMax,
                          profileHovered || profileOpen
#if defined(ARCTIC_STANDALONE_PREVIEW) && !defined(_WIN32)
                              || profileSection >= 0
#endif
                              ? ImGui::GetColorU32(arctic_theme::Accent()) : border,
                          appearance::Round(8.f) * scale);
            const ImTextureID avatarTexture = catalogue_images::GetProfileAvatar();
            if (avatarTexture != ImTextureID{}) {
                float avatarWidth = 1.f, avatarHeight = 1.f;
                catalogue_images::GetSize("local-profile-avatar", &avatarWidth, &avatarHeight);
                ImVec2 uvMin(0.f, 0.f), uvMax(1.f, 1.f);
                if (avatarWidth > avatarHeight && avatarWidth > 0.f) {
                    const float half = .5f * avatarHeight / avatarWidth;
                    uvMin.x = .5f - half; uvMax.x = .5f + half;
                } else if (avatarHeight > avatarWidth && avatarHeight > 0.f) {
                    const float half = .5f * avatarWidth / avatarHeight;
                    uvMin.y = .5f - half; uvMax.y = .5f + half;
                }
                draw->AddImageRounded(avatarTexture, avatarMin, avatarMax, uvMin, uvMax,
                                      IM_COL32_WHITE, avatarRadius);
            } else {
                draw->AddCircleFilled(avatarCenter, avatarRadius, ImGui::GetColorU32(arctic_theme::Button()), 48);
                draw->AddCircleFilled({avatarCenter.x, avatarCenter.y - 5.f * scale}, 4.4f * scale,
                                      ImGui::GetColorU32(arctic_theme::Muted()), 24);
                draw->AddBezierCubic({avatarCenter.x - 9.f*scale, avatarCenter.y + 10.f*scale},
                                     {avatarCenter.x - 9.f*scale, avatarCenter.y + 1.f*scale},
                                     {avatarCenter.x + 9.f*scale, avatarCenter.y + 1.f*scale},
                                     {avatarCenter.x + 9.f*scale, avatarCenter.y + 10.f*scale},
                                     ImGui::GetColorU32(arctic_theme::Muted()), 1.7f * scale);
            }
            draw->AddCircle(avatarCenter, avatarRadius, ImGui::GetColorU32(
                arctic_theme::Translucent(arctic_theme::Accent(), .7f)), 48, scale);

            // Native popup handles outside clicks and Escape without a modal.
            static bool showProfileDetails = false;
#if defined(ARCTIC_STANDALONE_PREVIEW) && !defined(_WIN32)
            if (profileAppearanceSearchPending) {
                profileAppearanceSearchPending = false;
                openProfile(0);
            }
#else
            static bool showProfileAppearance = false;
            if (profileAppearanceSearchPending) {
                showProfileAppearance = true;
                ImGui::OpenPopup("##profileSettings");
            }
#endif
            ImGui::SetNextWindowPos({avatarTileMax.x + 12.f*scale, avatarTileMax.y},
                                    ImGuiCond_Always, {0.f, 1.f});
            const float profilePopupWidth = 260.f*scale;
            const float profilePopupMaxHeight = std::max(1.f, avatarTileMax.y - ImGui::GetMainViewport()->WorkPos.y - 12.f*scale);
            ImGui::SetNextWindowSizeConstraints({profilePopupWidth, 0.f}, {profilePopupWidth, profilePopupMaxHeight});
            ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, appearance::Round(9.f)*scale);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {12.f*scale, 12.f*scale});
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, arctic_controls::BodySpacing(appearance::Density()));
            ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 1.f);
            ImGui::PushStyleColor(ImGuiCol_PopupBg, arctic_theme::Header());
            ImGui::PushStyleColor(ImGuiCol_Border, arctic_theme::Border());
            ImGui::PushStyleColor(ImGuiCol_HeaderHovered, arctic_theme::Translucent(arctic_theme::Accent(), .14f));
            ImGui::PushStyleColor(ImGuiCol_HeaderActive, arctic_theme::Translucent(arctic_theme::Accent(), .23f));
            MenuStackProbe("pre-profilesettings"); if (ImGui::BeginPopup("##profileSettings", ImGuiWindowFlags_NoMove |
                                  ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar |
                                  ImGuiWindowFlags_AlwaysAutoResize)) {
                const float portraitSize = 38.f*scale;
                const ImVec2 portraitAt = ImGui::GetCursorScreenPos();
                const ImVec2 portraitEnd(portraitAt.x+portraitSize, portraitAt.y+portraitSize);
                const ImVec2 portraitCenter(portraitAt.x+portraitSize*.5f, portraitAt.y+portraitSize*.5f);
                auto* popupDraw = ImGui::GetWindowDrawList();
                if (avatarTexture != ImTextureID{}) {
                    float w = 1.f, h = 1.f;
                    catalogue_images::GetSize("local-profile-avatar", &w, &h);
                    ImVec2 uvA(0.f,0.f), uvB(1.f,1.f);
                    if (w > h && w > 0.f) {
                        uvA.x = .5f-.5f*h/w; uvB.x = .5f+.5f*h/w;
                    } else if (h > w && h > 0.f) {
                        uvA.y = .5f-.5f*w/h; uvB.y = .5f+.5f*w/h;
                    }
                    popupDraw->AddImageRounded(avatarTexture, portraitAt, portraitEnd, uvA, uvB,
                                               IM_COL32_WHITE, portraitSize*.5f);
                } else {
                    popupDraw->AddCircleFilled(portraitCenter, portraitSize*.5f,
                                               ImGui::GetColorU32(arctic_theme::Button()), 32);
                    const ImU32 ink = ImGui::GetColorU32(arctic_theme::Muted());
                    popupDraw->AddCircleFilled({portraitCenter.x, portraitCenter.y-5.f*scale}, 4.f*scale, ink);
                    popupDraw->AddBezierCubic({portraitCenter.x-8.f*scale, portraitCenter.y+9.f*scale},
                                             {portraitCenter.x-8.f*scale, portraitCenter.y},
                                             {portraitCenter.x+8.f*scale, portraitCenter.y},
                                             {portraitCenter.x+8.f*scale, portraitCenter.y+9.f*scale},
                                             ink, 1.6f*scale);
                }
                popupDraw->AddCircle(portraitCenter, portraitSize*.5f,
                                     ImGui::GetColorU32(arctic_theme::Accent()), 32, scale);
                ImGui::Dummy({portraitSize, portraitSize});
                ImGui::SameLine();
                ImGui::BeginGroup();
                const auto& publicName = catalogue_images::GetProfileDisplayName();
                ImGui::PushTextWrapPos(0.f);
                ImGui::TextUnformatted(publicName.empty() ? "STEAM PROFILE" : publicName.c_str());
                ImGui::PopTextWrapPos();
                ImGui::TextDisabled("%s", !publicName.empty() ? "Steam profile" :
                    avatarTexture != ImTextureID{} ? "Personal avatar" : "No avatar loaded");
                ImGui::EndGroup();
                ImGui::Separator();
                if (arctic_ui::ProfileMenuRow("profileDetails","Profile settings",showProfileDetails,scale))
                    showProfileDetails = !showProfileDetails;
                if (showProfileDetails) {
                    ImGui::TextWrapped("Use your own avatar or run the Steam avatar refresh helper.");
                }
                bool accentPressed = false;
#if defined(ARCTIC_STANDALONE_PREVIEW) && !defined(_WIN32)
                if (arctic_ui::ProfileMenuRow("profileAppearance", "Appearance", false, scale, true, &accentPressed)) {
                    ImGui::CloseCurrentPopup();
                    openProfile(0);
                }
#else
                if (arctic_ui::ProfileMenuRow("profileAppearance","Appearance",showProfileAppearance,scale,true,&accentPressed))
                    showProfileAppearance = !showProfileAppearance;
#endif
                if (accentPressed) ImGui::OpenPopup("##profileAccentPicker");
#if !defined(ARCTIC_STANDALONE_PREVIEW) || defined(_WIN32)
                if (profileAppearanceSearchPending) {
                    profileAppearanceSearchPending = false;
                    if (searchRevealLabel == "Accent colour" || searchRevealLabel == "Accent preset" ||
                        searchRevealLabel == "Modify menu colour")
                        ImGui::OpenPopup("##profileAccentPicker");
                }
#endif
                {
                    arctic_colour::PopupStyle pickerStyle(scale);
                    if (ImGui::BeginPopup("##profileAccentPicker")) {
                        auto& accent = arctic_theme::MenuColour();
                        constexpr unsigned presets[] = {0xFF0066,0x359EFF,0xA578FF,0x46D6AD,0xFFBD59,0xE5E7EB};
                        constexpr const char* presetNames[] = {"Arctic pink","Ice blue","Violet","Mint","Amber","White"};
                        ImGui::TextUnformatted("ACCENT COLOUR");
                        for (int i = 0; i < IM_ARRAYSIZE(presets); ++i) {
                            if (i) ImGui::SameLine(0.f, 6.f*scale);
                            ImGui::PushID(i);
                            const ImVec2 at = ImGui::GetCursorScreenPos();
                            const float diameter = 24.f*scale;
                            const ImVec4 tint = arctic_theme::Rgb(presets[i]);
                            if (ImGui::InvisibleButton("##preset", {diameter,diameter}, ImGuiButtonFlags_EnableNav)) {
                                accent = tint;
                                profileSaved = false;
                            }
                            const bool chosen = std::abs(accent.x-tint.x)<.002f &&
                                                std::abs(accent.y-tint.y)<.002f &&
                                                std::abs(accent.z-tint.z)<.002f;
                            const ImVec2 center(at.x+diameter*.5f, at.y+diameter*.5f);
                            auto* pickerDraw = ImGui::GetWindowDrawList();
                            pickerDraw->AddCircleFilled(center, diameter*.38f, ImGui::GetColorU32(tint), 32);
                            if (chosen || ImGui::IsItemHovered())
                                pickerDraw->AddCircle(center, diameter*.48f, ImGui::GetColorU32(arctic_theme::Text()),32,scale);
                            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", presetNames[i]);
                            ImGui::PopID();
                        }
                        ImGui::SetNextItemWidth(-1.f);
                        if (ImGui::ColorPicker4("##customAccent", &accent.x,
                            ImGuiColorEditFlags_NoAlpha | ImGuiColorEditFlags_NoSidePreview |
                            ImGuiColorEditFlags_NoOptions | ImGuiColorEditFlags_PickerHueBar))
                            profileSaved = false;
                        ImGui::EndPopup();
                    }
                }
#if defined(ARCTIC_STANDALONE_PREVIEW) && !defined(_WIN32)
                if (arctic_ui::ProfileMenuRow("profileConfigRow", "Config", false, scale)) {
                    ImGui::CloseCurrentPopup();
                    openProfile(1);
                }
#else
                if (showProfileAppearance) {
                    auto& look = appearance::options;
                    const char* styles[] = {"Plain","Gradient","Grid","Hex","Diagonal","Dots","Diamonds","Crosshatch"};
                    ImGui::PushID("profileAppearance");
                    ImGui::TextUnformatted("Background style");
                    ImGui::SetNextItemWidth(-1.f);
                    if (ImGui::Combo("##backgroundStyle", &look.background, styles, IM_ARRAYSIZE(styles)))
                        profileSaved = false;
                    const auto appearanceSlider = [&](const char* id, const char* label, float& value,
                                                      float low, float high, bool percent) {
                        ImGui::PushID(id);
                        char displayValue[24];
                        std::snprintf(displayValue, sizeof(displayValue), percent ? "%.0f%%" : "%.1f",
                                      percent ? value*100.f : value);
                        ImGui::TextUnformatted(label);
                        ImGui::SameLine();
                        const float valueRight = ImGui::GetCursorPosX()+ImGui::GetContentRegionAvail().x;
                        ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), valueRight-ImGui::CalcTextSize(displayValue).x));
                        ImGui::TextDisabled("%s",displayValue);
                        ImGui::SetNextItemWidth(-1.f);
                        if (arctic_ui::SliderFloat("##value", &value, low, high, scale))
                            profileSaved = false;
                        ImGui::PopID();
                    };
                    appearanceSlider("backgroundTransparency", "Background transparency", look.backgroundTransparency, 0.f,1.f,true);
                    appearanceSlider("rounding", "Corner rounding", look.rounding, 0.f,20.f,false);
                    float panelTransparency = 1.f-look.opacity;
                    appearanceSlider("panelTransparency", "Panel transparency",panelTransparency,0.f,.65f,true);
                    look.opacity = 1.f-panelTransparency;
                    appearanceSlider("featureSize", "Feature size", look.fontScale,.75f,1.f,true);
                    float backgroundRgb[] = {look.backgroundR,look.backgroundG,look.backgroundB};
                    ImGui::TextUnformatted("Background colour");
                    ImGui::SetNextItemWidth(-1.f);
                    if (ImGui::ColorEdit3("##backgroundColour",backgroundRgb,ImGuiColorEditFlags_NoInputs)) {
                        look.backgroundR=backgroundRgb[0]; look.backgroundG=backgroundRgb[1]; look.backgroundB=backgroundRgb[2];
                        profileSaved=false;
                    }
                    ImGui::PopID();
                }
                arctic_settings::RenderProfileConfigMenu(scale);
#endif
                ImGui::Separator();
                ImGui::TextDisabled("ARCTIC / PROFILE");
                ImGui::SameLine();
                if (ImGui::SmallButton("Close")) ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
            }
            ImGui::PopStyleColor(4);
            ImGui::PopStyleVar(4);
        }
        auto* tabStorage = ImGui::GetStateStorage();
        const auto& category = sidebar.category(activeTab < 7 ? activeTab : 6);
        int child = activeTab < 7 ? sidebar.child(activeTab) : 0;
        const ImVec2 configAt =
            p(frameInset, 803.f - arctic_controls::FrameHeight * arctic_controls::scale / (2.f * scale));
        ImGui::SetCursorScreenPos(configAt);
        static bool resetConfirmRequested = false;
        if (arctic_ui::DropdownButton("##sidebarConfig",
                                      selectedConfig.empty() ? "Select config" : selectedConfig.c_str(),
                                      280.f * arctic_controls::scale, scale, true)) {
            // Opening the list is not a config operation. Do not replay
            // a previous operation's error as an error opening the selector.
            quickConfigFailed = false;
            RefreshConfigs();
            if (!selectedConfig.empty() &&
                std::find(configNames.begin(), configNames.end(), selectedConfig) == configNames.end())
                selectedConfig.clear();
            ImGui::OpenPopup("##sidebarConfigOptions");
        }
        // Native ImGui popup with a capped height and scrollable contents.
        // Keep BeginPopup/EndPopup explicitly paired and never load a config
        // while ImGui is drawing this popup (settings can change its styles).
        const int visibleRows = std::clamp(int(configNames.size()) + 2, 3, 9);
        const float configPopupHeight = (visibleRows * 30.f + 32.f) * scale;
        ImGui::SetNextWindowPos({configAt.x, configAt.y - configPopupHeight - 6.f * scale}, ImGuiCond_Appearing);
        ImGui::SetNextWindowSize({280.f * arctic_controls::scale, configPopupHeight}, ImGuiCond_Appearing);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, appearance::Round(9.f) * scale);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.f * scale, 12.f * scale));
        ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.f, .5f));
        ImGui::PushStyleVar(ImGuiStyleVar_SelectableRounding, appearance::Round(7.f)*scale);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{6.f*scale,4.f*scale});
        ImGui::PushStyleColor(ImGuiCol_PopupBg, arctic_theme::Header());
        ImGui::PushStyleColor(ImGuiCol_Border, arctic_theme::Border());
        ImGui::PushStyleColor(ImGuiCol_Header, arctic_theme::Translucent(arctic_theme::Accent(),.20f));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, arctic_theme::Translucent(arctic_theme::Accent(),.14f));
        ImGui::PushStyleColor(ImGuiCol_HeaderActive, arctic_theme::Translucent(arctic_theme::Accent(),.23f));
        MenuStackProbe("pre-sidebarconfig"); if (ImGui::BeginPopup("##sidebarConfigOptions", ImGuiWindowFlags_NoMove)) {
            if (configNames.empty())
                ImGui::TextDisabled("No saved configs");
            for (const auto& name : configNames) {
                const bool selected = selectedConfig == name;
                if (ImGui::Selectable(name.c_str(), selected, 0, ImVec2(0, 24.f * scale))) {
                    queuedQuickLoad = name;
                    queuedQuickSave.clear();
                    queuedQuickSaveRequested = false;
                    ImGui::CloseCurrentPopup();
                }
                if (selected)
                    ImGui::SetItemDefaultFocus();
            }
            if (quickConfigFailed)
                ImGui::TextColored(ImVec4(.94f, .52f, .57f, 1), "%s", configStatus.c_str());
            ImGui::Separator();
            if (ImGui::Selectable("Save current config",false,0,{0.f,24.f*scale})) {
                queuedQuickLoad.clear();
                queuedQuickSave = selectedConfig.empty() ? std::string(configName) : selectedConfig;
                if (queuedQuickSave.empty() || queuedQuickSave.find_first_not_of(' ') == std::string::npos)
                    queuedQuickSave = "My config";
                queuedQuickSaveRequested = true;
                ImGui::CloseCurrentPopup();
            }
            if (ImGui::Selectable("Reset settings...",false,0,{0.f,24.f*scale})) {
                resetConfirmRequested = true;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::PopStyleColor(5);
        ImGui::PopStyleVar(5);
        if (resetConfirmRequested) {
            ImGui::OpenPopup("Reset settings?");
            resetConfirmRequested = false;
        }
        if (arctic_ui::ResetSettingsModal("Reset settings?", scale))
            queuedQuickReset = true;
        const ImGuiID lastTabId = ImGui::GetID("##lastContentTab");
        const ImGuiID tabTimeId = ImGui::GetID("##tabFadeTime");
        const int pageKey = activeTab * 8 + child
#if defined(ARCTIC_STANDALONE_PREVIEW) && !defined(_WIN32)
            + (profileSection >= 0 ? 64 + profileSection : 0)
#endif
            ;
        const int lastTab = tabStorage->GetInt(lastTabId, pageKey);
        const bool pageChanged = lastTab != pageKey;
        if (pageChanged)
            tabStorage->SetFloat(tabTimeId, float(ImGui::GetTime()));
        tabStorage->SetInt(lastTabId, pageKey);
        const float elapsed = float(ImGui::GetTime()) - tabStorage->GetFloat(tabTimeId, -1.f);
        const float fade = settingsLeft[0] && appearance::options.tabFades
                               ? .35f + .65f * std::clamp(elapsed / appearance::Duration(.18f), 0.f, 1.f)
                               : 1.f;
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * fade);
        const char* heading = settingsSearch[0] ? "Search results" : category.label;
#if defined(ARCTIC_STANDALONE_PREVIEW) && !defined(_WIN32)
        if (!settingsSearch[0] && profileSection >= 0)
            heading = "PROFILE";
#endif
        constexpr const char* descriptions[] = {"Aim behaviour and targeting.",
                                                "Player and world overlays.",
                                                "Finishes and local presets.",
                                                "Movement and utility settings.",
                                                "Browse the existing feature reference.",
                                                "World entities and environment.",
                                                "Live players and individual preferences."};
        constexpr const char* visualDescriptions[] = {"Player boxes, labels and indicators.",
                                                      "Dropped items and environment.", "Camera, crosshair and radar.",
                                                      "Model tint, lighting and overlays."};
        const char* subtitle = settingsSearch[0]                    ? "Find settings, weapons and finishes."
                               : (activeTab == 1 || activeTab == 5) ? visualDescriptions[visualSubtab]
                                                                    : descriptions[activeTab];
#if defined(ARCTIC_STANDALONE_PREVIEW) && !defined(_WIN32)
        if (!settingsSearch[0] && profileSection >= 0)
            subtitle = "Appearance and configurations.";
#endif
        arctic_controls::PageTitle(draw, ImGui::GetFont(), p(frameInset, 97), heading, subtitle,
                                   ImGui::GetColorU32(arctic_theme::Accent()), ThemeText());
        const ImVec2 headerRight = p(bodyWidth - frameInset, 97);
        auto headerToggle = [&](const char* id, const char* label, bool* value) {
            const float centreY = headerRight.y + 19.f * arctic_controls::titleScale;
            const float fontSize = appearance::Font(14.f) * scale;
            const ImVec2 extent = ImGui::GetFont()->CalcTextSizeA(fontSize, FLT_MAX, 0, label);
            const float height = arctic_controls::Grid(ui::TOGGLE_H);
            const ImVec2 toggleAt(headerRight.x - arctic_controls::Grid(ui::TOGGLE_W), centreY - height * .5f);
            const float labelX = toggleAt.x - arctic_controls::Grid(ui::DOT_GAP) - extent.x;
            arctic_ui::Text(draw, ImGui::GetFont(), fontSize, {labelX, centreY - extent.y * .5f}, ThemeText(), label);
            return arctic_ui::Toggle(id, toggleAt, value, scale);
        };
        if ((activeTab == 1 || activeTab == 5) && !settingsSearch[0]) {
            constexpr const char* labels[] = {"Players", "World", "View", "Effects"};
            constexpr arctic_tabs::Icon icons[] = {arctic_tabs::Icon::Player, arctic_tabs::Icon::World,
                                                   arctic_tabs::Icon::View, arctic_tabs::Icon::Effects};
            const float gap = cardGap, width = (bodyWidth - 2 * frameInset - 3 * gap) / 4.f;
            for (int i = 0; i < 4; ++i) {
                ImGui::PushID(200 + i);
                const float x = frameInset + i * (width + gap);
                if (arctic_tabs::Button(labels[i], icons[i], p(x, 174), p(x + width, 219), visualSubtab == i,
                                        settingsLeft[0], scale)) {
                    visualSubtab = i;
                    activeTab = i == arctic_sidebar::World ? 5 : 1;
                    sidebar.selected[1] = i;
                    child = i;
                    characterPreviewOpen = false;
                }
                ImGui::PopID();
            }
        }
        if (activeTab == 0 && !settingsSearch[0]) {
            if (headerToggle("##legitGlobalOverride", "Global Override", &aimProfiles.globalOverride)) {
                profileSaved = false;
                if (!aimProfiles.globalOverride)
                    aimConfigScope = 0;
                capturingAimKey = capturingTriggerKey = false;
                aimMovementOpen = false;
                editedColour = nullptr;
            }

            // Weapon groups remain text-only and keep their existing selection logic.
            const char* labels[] = {"Global", "Rifles", "SMGs", "Pistols", "Snipers", "Shotguns", "LMGs"};
            const int categories[] = {-1, 2, 1, 0, 3, 4, 5};
            constexpr int groupCount = 7;
            const float gap = cardGap;
            const float width = (bodyWidth - 2 * frameInset - (groupCount - 1) * gap) / groupCount;
            constexpr float tabTop = 174.f, tabHeight = 45.f;
            for (int tab = 0; tab < groupCount; ++tab) {
                ImGui::PushID(800 + tab);
                ImGui::BeginDisabled(tab != 0 && !aimProfiles.globalOverride);
                const bool selected =
                    tab == 0 ? aimConfigScope == 0 : aimConfigScope == 1 && aimConfigCategory == categories[tab];
                const float x = frameInset + tab * (width + gap);
                const ImVec2 tabMin = p(x, tabTop), tabMax = p(x + width, tabTop + tabHeight);
                const bool clicked = arctic_tabs::Button(labels[tab], arctic_tabs::Icon::None,
                                                         tabMin, tabMax, selected, settingsLeft[0], scale);
                if (clicked) {
                    aimConfigScope = tab ? 1 : 0;
                    if (tab) {
                        aimConfigCategory = categories[tab];
                        aimProfiles.Enable(aimConfigCategory, true);
                    }
                    capturingAimKey = capturingTriggerKey = false;
                    editedColour = nullptr;
                    aimMovementOpen = false;
                }
                ImGui::EndDisabled();
                ImGui::PopID();
            }
        }
        bool openColourPicker = false;
        static bool pickerPreviewShown = false;
        if (arctic_environment::Read("ARCTIC_CAPTURE") && arctic_environment::Read("ARCTIC_COLOUR_PREVIEW") &&
            !pickerPreviewShown) {
            editedColour = &espPalette.name;
            editedColourTitle = "Player name";
            editedColourPopupPos = p(320, 150);
            openColourPicker = true;
            pickerPreviewShown = true;
        }
        constexpr float contentLeft = frameInset, contentRight = bodyWidth - frameInset;
        const float contentTop = settingsSearch[0]                                      ? 174.f
                                 : activeTab == 0                                       ? 244.f
                                 : (activeTab == 1 || activeTab == 5)                   ? 244.f
                                                                                        : 174.f;
        constexpr float contentBottom = 743.f;
        const float panelGap = cardGap;
        const float stackGap = arctic_presentation::StackGap;
        const float contentWidth = contentRight - contentLeft;
        if (activeTab == 1 && !settingsSearch[0]) {
            const ImVec2 at = p(frameWidth - 165.f - frameInset, 97), size(165 * scale, 48 * scale);
            ImGui::SetCursorScreenPos(at);
            if (arctic_ui::Button("##playerPreviewButton", size))
                characterPreviewOpen = !characterPreviewOpen;
            const ImVec2 end = ImGui::GetItemRectMax();
            draw->AddRect(at, end, inlinePreviewOpen ? ImGui::GetColorU32(arctic_theme::Accent()) : border,
                          appearance::Round(7) * scale);
            const char* label = inlinePreviewOpen ? "Hide Preview" : "Preview";
            const float fontSize = appearance::Font(14.f) * scale;
            const auto textSize = ImGui::GetFont()->CalcTextSizeA(fontSize, FLT_MAX, 0, label);
            const float left = (at.x + end.x - textSize.x - 30 * scale) * .5f;
            const float middle = (at.y + end.y) * .5f;
            arctic_tabs::DrawIcon(draw, arctic_tabs::Icon::Player, {left + 10 * scale, middle}, scale, ThemeText());
            arctic_ui::Text(draw, ImGui::GetFont(), fontSize, {left + 30 * scale, middle - textSize.y * .5f},
                            ThemeText(), label);
        }
        const bool showPlayerPreview = inlinePreviewOpen;
        // Match the feature-card gap and preserve the same outer right inset.
        const float previewLeft = contentRight + panelGap;
        const float previewWidth = frameWidth - (bodyWidth - contentRight) - previewLeft;
        const float settingsWidth = contentWidth;
        const float leftColumnWidth = (settingsWidth - panelGap) * .5f;
        const float rightColumnWidth = settingsWidth - panelGap - leftColumnWidth;
        const bool playerPage = activeTab == 1 && visualSubtab == 0 && !settingsSearch[0];
        float panelTop = contentTop;
        using PanelColumns = panel_layouts::Columns;
        auto& panelLayouts = panel_layouts::Get();
        // Keep the drag ID independent of the search cache and player selection.
        // lazyStatic<T>() shares one instance for each T, not each call site.
        struct PanelDragState {
            std::string panel;
        };
        auto& draggedPanel = arctic::lazyStatic<PanelDragState>().panel;
        static int dragTab = -1;
        static bool dragCancelled = false;
        struct PanelBounds {
            const char* id;
            int column;
            float left, top, right, bottom;
        };
        std::vector<PanelBounds> panelBounds;
        auto& layout = panelLayouts[activeTab][child];
        PanelColumns defaults;
        if (activeTab == 0)
            defaults = legit_layout::DefaultPanels();
        else if (activeTab == 6)
            defaults = {{{"##livePlayerRoster"}, {"##livePlayerControls"}}};
        else if (activeTab == 3)
            defaults = {{{"##miscFeatures", "##miscMatch"}, {"##miscMovement", "##miscHud"}}};
        else if (activeTab == 5)
            defaults = {{{"##worldObjects", "##worldLoot"}, {"##worldPreview"}}};
        else if (activeTab == 1) {
            if (child == arctic_sidebar::Players)
                defaults = {{{"##playerCard"}, {"##espMisc", "##espChams"}}};
            else if (child == arctic_sidebar::View)
                defaults = {{{"##viewCamera", "##worldLineups"}, {"##viewRadar", "##worldExtras"}}};
            else if (child == arctic_sidebar::Effects)
                defaults = {{{"##effectsCard", "##soulCard"}, {"##soundCard"}}};

        }
        std::set<std::string> validPanels, registeredPanels;
        for (const auto& column : defaults)
            for (const auto& id : column)
                validPanels.insert(id);
        for (auto& column : layout) {
            column.erase(std::remove_if(column.begin(), column.end(),
                                        [&](const auto& id) {
                                            return !validPanels.count(id) || !registeredPanels.insert(id).second;
                                        }),
                         column.end());
        }
        for (int c = 0; c < 2; ++c)
            for (const auto& id : defaults[c])
                if (registeredPanels.insert(id).second)
                    layout[c].push_back(id);
        // Three cards use a 2+1 grid and four cards use a 2+2 grid.
        if (validPanels.size() > 2 && validPanels.size() <= 4) {
            for (int c = 0; c < 2; ++c) {
                while (layout[c].size() > 2) {
                    layout[1 - c].push_back(std::move(layout[c].back()));
                    layout[c].pop_back();
                }
            }
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
            dragCancelled = false;
        const bool escapeDrag = ImGui::IsKeyPressed(ImGuiKey_Escape);
        if (dragTab != pageKey || settingsSearch[0] || escapeDrag) {
            if (!draggedPanel.empty() || escapeDrag)
                dragCancelled = ImGui::IsMouseDown(ImGuiMouseButton_Left);
            draggedPanel.clear();
        }

        // Closes any card left open when the frame scope exits, so an exception
        // unwinding past endCard() cannot desync the ImGui child stack.
        MenuStackProbe("pre-guard"); struct CardGuard {
            int* open;
            float scale;
            bool* body;
            ~CardGuard() {
                if (*body) {
                    ImGui::EndChild();
                    *body = false;
                }
                while (*open > 0) {
                    --*open;
                    arctic_ui::ScrollEndShadow(scale);
                    ImGui::EndChild();
                    ImGui::PopStyleColor(2);
                    ImGui::PopStyleVar(2);
                }
            }
        };
        int openCards = 0;
        bool panelBodyOpen = false, panelBodyVisible = false;
        std::string scrollPanelId;
        float scrollPanelChrome = 0;
        const CardGuard cardGuard{&openCards, scale, &panelBodyOpen};
        MenuStackProbe("post-guard"); if(FILE*_bf=fopen("C:/Users/Owner/Documents/Cheating/bc.log","a")){fprintf(_bf,"after-guard\n");fclose(_bf);}
        ImVec2 libraryButtonAt{};
        float libraryButtonWidth = 0.f;

        // Keep measured row heights stable across small cursor/rounding changes.
        // Commit larger layout changes only after three consecutive observations.
        struct PanelHeightSample {
            float accepted = 0.f;
            float pending = 0.f;
            int samples = 0;
            int lastFrame = -1;
        };
        static std::map<std::string, PanelHeightSample> naturalPanelHeights;
        std::vector<arctic_presentation::Column> columns;
        MenuStackProbe("pre-columns");
        try {
        { char sz[64]; std::snprintf(sz, sizeof sz, "layout-size=%zu", static_cast<size_t>(layout.size())); MenuStackProbe(sz); }
        for (const auto& ids : layout) { MenuStackProbe("iter"); { if(FILE*p=fopen("C:/Users/Owner/Documents/Cheating/bc3.log","a")){fprintf(p,"colsz=%zu\n",ids.size());fclose(p);} }
            if (ids.empty()) { columns.push_back(arctic_presentation::Column{}); continue; }
            arctic_presentation::Column panels; { if(FILE*p=fopen("C:/Users/Owner/Documents/Cheating/bc3.log","a")){fputs("col-open\n",p);fclose(p);} } MenuStackProbe("after-panels");
            for (const auto& name : ids) { MenuStackProbe("inner");
                { if(FILE*p=fopen("C:/Users/Owner/Documents/Cheating/bc3.log","a")){fprintf(p,"prefind n=%zu\n",name.size());fclose(p);} } MenuStackProbe("pre-find"); { char mb[64]; std::snprintf(mb, sizeof mb, "map-size=%zu", naturalPanelHeights.size()); MenuStackProbe(mb); } { char nb[128]; std::snprintf(nb, sizeof nb, "name=%s len=%zu", name.c_str(), name.size()); MenuStackProbe(nb); } const auto measured = naturalPanelHeights.find(name); MenuStackProbe("in-columns"); { if(FILE*p=fopen("C:/Users/Owner/Documents/Cheating/bc3.log","a")){fputs("postfind\n",p);fclose(p);} }
                // Measured body height takes precedence over the first-frame estimate.
                const float desired = measured != naturalPanelHeights.end() ? measured->second.accepted
                    : 260.f;
                // All stack columns share aligned row boundaries and a common bottom.
                panels.push_back({name, desired, false});
            }
            columns.push_back(std::move(panels));
        MenuStackProbe("post-columns");
        }
} catch (...) { MenuStackProbe("layout-throw"); }
MenuStackProbe("post-loop");
#if defined(ARCTIC_STANDALONE_PREVIEW) && !defined(_WIN32)
        static arctic_presentation::AlignedPreviewCache previewLayoutCache;
        const auto& naturalFrames = previewLayoutCache.Get(columns, contentLeft, panelTop,
                                                           settingsWidth, contentBottom-panelTop);
#else
        MenuStackProbe("pre-arrange");
        { if(FILE*p=fopen("C:/Users/Owner/Documents/Cheating/bc2.log","a")){fputs("STAG-postmap\n",p);fclose(p);} } const auto naturalFrames = arctic_presentation::ArrangeAligned(columns, contentLeft, panelTop,
                                                                 settingsWidth, contentBottom-panelTop);
#endif

        { if(FILE*p=fopen("C:/Users/Owner/Documents/Cheating/bc2.log","a")){fputs("STAG-postarrange\n",p);fclose(p);} } auto beginCard = [&](const char* id, const char* title, int column, int row = 0, int rows = 1) {
            const bool preview = column == 2;
            const bool movable = !preview && !settingsSearch[0] && validPanels.count(id);
            if (movable) {
                for (int c = 0; c < 2; ++c) {
                    const auto found = std::find(layout[c].begin(), layout[c].end(), id);
                    if (found == layout[c].end())
                        continue;
                    column = c;
                    row = static_cast<int>(found - layout[c].begin());
                    rows = static_cast<int>(layout[c].size());
                    break;
                }
            }
            const bool fullWidth = !preview && (column < 0 || (layout[0].empty() != layout[1].empty()));
            float x =
                preview ? previewLeft : contentLeft + (fullWidth || column == 0 ? 0.f : leftColumnWidth + panelGap);
            float w = preview     ? previewWidth
                      : fullWidth ? settingsWidth
                                  : (column == 0 ? leftColumnWidth : rightColumnWidth);
            float h = (contentBottom - panelTop - stackGap * (rows - 1)) / rows;
            float y = panelTop + row * (h + stackGap);
            const float slide =
                settingsLeft[0] && appearance::options.tabSlides
                    ? 9.f * std::pow(1.f - std::clamp(elapsed / appearance::Duration(.18f), 0.f, 1.f), 3.f)
                    : 0.f;
            y += slide;
            const bool fixedConfig = activeTab == 4 && std::string_view(id) == "##configCard";
            if (movable) {
                const auto frame=std::find_if(naturalFrames.begin(),naturalFrames.end(),
                    [&](const auto& value) { return value.id==id; });
                if (frame!=naturalFrames.end()) {
                    x=frame->x; y=frame->y+slide; w=frame->width; h=frame->height;
                }
            }
            if (fixedConfig) {
                const float buttonHeight = arctic_controls::LayoutGrid(ui::ROW_H) / scale;
                h = std::max(1.f, h - buttonHeight - panelGap * .5f);
                libraryButtonAt = p(x, y + h + panelGap * .5f);
                libraryButtonWidth = w * scale;
            }
            // Snap both shared edges, not the width/height independently.
            // Adjacent cards therefore use the same physical pixel grid.
            const auto snap = [](ImVec2 v) { return ImVec2(std::round(v.x), std::round(v.y)); };
            const ImVec2 cardMin = snap(p(x, y));
            const ImVec2 cardMax = snap(p(x + w, y + h));
            const ImVec2 cardSize(std::max(1.f, cardMax.x - cardMin.x),
                                  std::max(1.f, cardMax.y - cardMin.y));
            if (movable)
                panelBounds.push_back({id, column, cardMin.x, cardMin.y, cardMax.x, cardMax.y});
            const float padding = arctic_controls::LayoutGrid(arctic_controls::compactRows ? 10.f : ui::CARD_PAD);
            const bool floatingTitle = title && *title;
            const bool nestedScroll = !fixedConfig && (!preview || std::string_view(id) == "##aimMovementPanel");
            ImGui::SetCursorScreenPos(cardMin);
            // Nested cards have a fixed heading and one scroll owner. Keep the
            // horizontal margins, add the heading's top margin explicitly,
            // and let the body reach the bottom border instead of clipping early.
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(padding, nestedScroll ? 0.f : padding));
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, arctic_controls::LayoutGrid(ui::CARD_RADIUS));
            const ImVec4 cardFill = arctic_theme::Translucent(arctic_theme::Panel(), appearance::options.opacity);
            ImGui::PushStyleColor(ImGuiCol_ChildBg, cardFill);
            ImGui::PushStyleColor(ImGuiCol_Border, arctic_theme::Border());
            if (nestedScroll)
                ImGui::SetNextWindowScroll({0.f, 0.f});
            const bool childVisible = ImGui::BeginChild(
                id, cardSize, ImGuiChildFlags_Borders,
                ImGuiWindowFlags_NoScrollbar |
                    ImGuiWindowFlags_NoScrollWithMouse);
            ++openCards;
            if (childVisible && !nestedScroll && !fixedConfig)
                arctic_ui::SmoothChildScroll(scale);
            if (!nestedScroll && activeTab == 0 && pageChanged)
                ImGui::SetScrollY(0.f);
            if (childVisible && nestedScroll)
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + padding);
            ImGui::PopStyleColor(2);
            ImGui::PushStyleColor(ImGuiCol_ChildBg, cardFill);
            ImGui::PushStyleColor(ImGuiCol_Border, arctic_theme::Border());
            if (childVisible && floatingTitle) {
                ImGui::PushFont(titleFont ? titleFont : ImGui::GetFont(), arctic_presentation::HeadingSize * scale);
                const auto content = ImGui::GetCursorScreenPos();
                const ImVec2 label(content.x + 11.f * scale, content.y);
                ImU32 ink = ThemeText();
                if (movable) {
                    ImGui::InvisibleButton("##panelHeading", {std::max(1.f, cardSize.x - 2 * padding), 19 * scale});
                    if (ImGui::IsItemHovered())
                        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
                    if (!dragCancelled && ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                        draggedPanel = id;
                        dragTab = pageKey;
                        ink = ImGui::GetColorU32(arctic_theme::Accent());
                    }
                } else
                    ImGui::Dummy({0, 19 * scale});
                auto* cardDraw = ImGui::GetWindowDrawList();
                cardDraw->AddRectFilled(content, {content.x+arctic_presentation::AccentWidth*scale,content.y+19.f*scale},
                                        ImGui::GetColorU32(arctic_theme::Accent()));
                arctic_ui::Text(cardDraw, label, ink, title);
                cardDraw->AddLine({cardMin.x + padding, content.y + (arctic_controls::compactRows ? 23.f : 26.f) * scale},
                                  {cardMin.x + cardSize.x - padding, content.y + (arctic_controls::compactRows ? 23.f : 26.f) * scale},
                                  ImGui::GetColorU32(arctic_theme::Border()), scale);
                ImGui::PopFont();
                ImGui::SetCursorScreenPos(
                    {content.x, content.y + (arctic_controls::compactRows ? 23.f : 26.f) * scale + arctic_controls::LayoutGrid(arctic_controls::compactRows ? 4.f : ui::DOT_GAP)});
            }
            if (childVisible && nestedScroll) {
                scrollPanelId = id;
                scrollPanelChrome = (ImGui::GetCursorScreenPos().y - ImGui::GetWindowPos().y) / scale;
                // Every nested scroll body uses the same remaining inner height.
                // The outer card geometry still determines the grid and margins.
                panelBodyVisible = arctic_ui::BeginPanelBody(scale, arctic_ui::kPanelBodyRows, true);
                panelBodyOpen = true;
                return panelBodyVisible;
            }
            return childVisible;
        };
        auto endCard = [&]() {
            if (panelBodyOpen) {
                const float natural=arctic_ui::EndPanelBody(scale)+scrollPanelChrome;
                if (panelBodyVisible && !scrollPanelId.empty() && std::isfinite(natural) && natural > scrollPanelChrome) {
                    auto& sample = naturalPanelHeights[scrollPanelId];
                    const float tolerance = std::max(1.f, 2.f / scale);
                    const float measured = std::round(natural * scale) / scale;
                    const int frame = ImGui::GetFrameCount();
                    if (sample.accepted <= 0.f) {
                        sample.accepted = measured;
                        sample.samples = 0;
                    } else if (std::abs(measured - sample.accepted) <= tolerance) {
                        sample.samples = 0;
                    } else {
                        if (sample.samples == 0 || sample.lastFrame != frame - 1 ||
                            std::abs(measured - sample.pending) > tolerance) {
                            sample.pending = measured;
                            sample.samples = 1;
                        } else if (++sample.samples >= 3) {
                            sample.accepted = measured;
                            sample.samples = 0;
                        }
                    }
                    sample.lastFrame = frame;
                }
                panelBodyOpen = false;
            } else
                arctic_ui::ScrollEndShadow(scale);
            if (openCards > 0)
                --openCards;
            ImGui::EndChild();
            ImGui::PopStyleColor(2);
            ImGui::PopStyleVar(2);
        };
        auto section = [&](const char* title) {
            ImGui::Spacing();
            const auto at = ImGui::GetCursorScreenPos();
            ImGui::PushFont(titleFont ? titleFont : ImGui::GetFont(), arctic_presentation::HeadingSize * scale);
            ImGui::SetCursorScreenPos({at.x+11.f*scale,at.y});
            ImGui::TextUnformatted(title);
            ImGui::GetWindowDrawList()->AddRectFilled(at,
                {at.x+arctic_presentation::AccentWidth*scale,at.y+19.f*scale},
                ImGui::GetColorU32(arctic_theme::Accent()));
            ImGui::PopFont();
            ImGui::Separator();
        };
        bool colourPickerDrawn = false;
        auto drawLiveColourPicker = [&]() {
            static ImVec4 openingColour, openingModel, openingGlow;
            colourPickerDrawn = true;
            if (openColourPicker) {
                ImGui::OpenPopup("##LiveColourPicker");
                openColourPicker = false;
                ImGui::SetNextWindowPos(
                    ImVec2(std::clamp(editedColourPopupPos.x, 12.f, std::max(12.f, display.x - 264 * scale - 12)),
                           std::clamp(editedColourPopupPos.y, 12.f, std::max(12.f, display.y - 480 * scale - 12))),
                    ImGuiCond_Appearing);
            }
            arctic_colour::PopupStyle pickerStyle(scale);
            MenuStackProbe("pre-livecolour"); if (ImGui::BeginPopup("##LiveColourPicker", ImGuiWindowFlags_NoMove)) {
                if (editedColour) {
                    ImGui::PushFont(titleFont ? titleFont : ImGui::GetFont(), 14 * scale);
                    ImGui::TextUnformatted("Colour");
                    ImGui::PopFont();
                    ImGui::TextDisabled("%s", editedColourTitle.c_str());
                    ImGui::Separator();
                    const bool visibleChams = editedColour == &chamsVisible || editedColour == &chamsVisibleGlow;
                    const bool hiddenChams = editedColour == &chamsOccluded || editedColour == &chamsHiddenGlow;
                    const float* resetColour = &openingColour.x;
                    if (ImGui::IsWindowAppearing())
                        openingColour = *editedColour;
                    if (chamsMode == 3 && (visibleChams || hiddenChams)) {
                        ImVec4* model = visibleChams ? &chamsVisible : &chamsOccluded;
                        ImVec4* glow = visibleChams ? &chamsVisibleGlow : &chamsHiddenGlow;
                        if (ImGui::IsWindowAppearing()) {
                            openingModel = *model;
                            openingGlow = *glow;
                        }
                        if (ImGui::RadioButton("Model", editedColour == model))
                            editedColour = model;
                        ImGui::SameLine();
                        if (ImGui::RadioButton("Glow", editedColour == glow))
                            editedColour = glow;
                        resetColour = editedColour == model ? &openingModel.x : &openingGlow.x;
                        ImGui::Separator();
                    }
                    if (editedColour == &studioGlow.visible || editedColour == &studioGlow.occluded) {
                        static ImVec4 openingVisible, openingOccluded;
                        if (ImGui::IsWindowAppearing()) {
                            openingVisible = studioGlow.visible;
                            openingOccluded = studioGlow.occluded;
                        }
                        if (ImGui::RadioButton("Visible", editedColour == &studioGlow.visible))
                            editedColour = &studioGlow.visible;
                        ImGui::SameLine();
                        if (ImGui::RadioButton("Occluded", editedColour == &studioGlow.occluded))
                            editedColour = &studioGlow.occluded;
                        resetColour = editedColour == &studioGlow.visible ? &openingVisible.x : &openingOccluded.x;
                        ImGui::Separator();
                    }
                    const bool boxOutline = editedColour == &espPalette.box || editedColour == &espPalette.box3d;
                    ImVec4* background = boxOutline ? &espBoxFillColour : nullptr;
                    if (editedColour == &espPalette.weapon)
                        background = &espPalette.weaponBackground;
                    if (editedColour == &espPalette.distance)
                        background = &espPalette.distanceBackground;
                    if (editedColour == &espPalette.details[2])
                        background = &espPalette.kitBackground;
                    if (editedColour == &espPalette.world[0])
                        background = &espPalette.droppedWeaponBackground;
                    if (editedColour == &espPalette.details[3])
                        background = &espPalette.bombBackground;
                    static bool editBackground = false;
                    static ImVec4 openingBackground;
                    if (ImGui::IsWindowAppearing()) {
                        editBackground = false;
                        if (background)
                            openingBackground = *background;
                    }
                    auto* target = editedColour;
                    if (background) {
                        if (ImGui::RadioButton(boxOutline ? "Outline" : "Icon / text", !editBackground))
                            editBackground = false;
                        ImGui::SameLine();
                        if (ImGui::RadioButton(boxOutline ? "Fill" : "Background", editBackground))
                            editBackground = true;
                        ImGui::Separator();
                        if (editBackground) {
                            target = background;
                            resetColour = &openingBackground.x;
                        }
                    }
                    ImGui::PushID(target);
                    if (arctic_colour::Draw(&target->x, scale, true, resetColour) && target != &studioGlow.visible &&
                        target != &studioGlow.occluded)
                        profileSaved = false;
                    ImGui::PopID();
                }
                ImGui::EndPopup();
            }
        };
        auto colourRow = [&](const char* id, const char* title, ImVec4& colour) {
            ImGui::PushID(id);
            ImGui::BeginGroup();
            const ImVec2 at = ImGui::GetCursorScreenPos();
            arctic_ui::Text(ImGui::GetWindowDrawList(), ImGui::GetFont(),
                            arctic_controls::BodyFontSize(), ImVec2(at.x, at.y + 2 * scale),
                            ImGui::GetColorU32(ImGuiCol_Text), title);
            const ImVec2 more(arctic_controls::RightEdge() - 18.f * arctic_controls::scale, at.y);
            if (arctic_ui::MoreButton("##colour", more, scale)) {
                editedColour = &colour;
                editedColourEnabled = nullptr;
                editedColourTitle = title;
                editedColourPopupPos = more;
                openColourPicker = true;
            }
            ImGui::EndGroup();
            ImGui::PopID();
        };
        auto check = [&](const char* id, const char* title, bool& value, ImVec4* colour = nullptr, bool always = false,
                         bool markProfileDirty = true, const char* display = nullptr, bool expandable = false) {
            if (!always && !matches(title))
                return false;
            ImGui::PushID(id);
            ImGui::BeginGroup();
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const float labelFontSize = arctic_controls::BodyFontSize();
            const float labelY = at.y + (arctic_controls::Grid(arctic_controls::RowUnits()) - labelFontSize) * .5f;
            const float rowRight = at.x + ImGui::GetContentRegionAvail().x;
            // Reserve the trailing control block before drawing the label, so a
            // long name clips instead of running under the hex, dots or switch.
            float labelRight = rowRight - arctic_controls::Grid(ui::TOGGLE_W) - arctic_controls::Grid(ui::DOT_GAP);
            if (colour)
                labelRight -= arctic_controls::Grid(ui::SWATCH_W) + arctic_controls::Grid(ui::DOTS_W) +
                              arctic_controls::Grid(ui::VALUE_W) + 4.f * arctic_controls::Grid(ui::DOT_GAP);
            auto* labelDraw = ImGui::GetWindowDrawList();
            labelDraw->PushClipRect(
                {at.x, labelY - 2 * scale},
                {std::max(at.x + 1.f, labelRight - 6.f * scale), labelY + labelFontSize + 2 * scale}, true);
            arctic_ui::Text(labelDraw, ImGui::GetFont(), labelFontSize,
                            ImVec2(at.x + (expandable ? arctic_ui::AccordionIndent() : 0.f), labelY),
                            ImGui::GetColorU32(ImGuiCol_Text), display ? display : title);
            labelDraw->PopClipRect();
            const ImVec2 togglePos{rowRight - arctic_controls::Grid(ui::TOGGLE_W), arctic_controls::SwitchTop(at.y)};
            if (colour) {
                const ImVec2 dots{togglePos.x - arctic_controls::Grid(ui::DOT_GAP), togglePos.y};
                const bool clicked = arctic_ui::ColourControls("##colour", dots, *colour, scale);
                if (clicked) {
                    editedColour = colour;
                    editedColourEnabled = nullptr;
                    editedColourTitle = title;
                    editedColourPopupPos = dots;
                    openColourPicker = true;
                }
            }
            const float toggleScale = arctic_controls::scale;
            const bool changed = arctic_ui::Toggle("##toggle", togglePos, &value, toggleScale);
            if (changed && markProfileDirty)
                profileSaved = false;
            ImGui::SetCursorScreenPos(at);
            ImGui::Dummy({0, std::max(0.f, arctic_controls::Grid(arctic_controls::RowUnits()) - ImGui::GetStyle().ItemSpacing.y)});
            ImGui::EndGroup();
            reveal(title);
            ImGui::PopID();
            return changed;
        };
        auto select = [&](const char* id, const char* title, const char* const* options, int count, int& value,
                          ImVec4* colour = nullptr, bool showMore = true, const char* display = nullptr,
                          bool expandable = false) {
            if (!matches(title))
                return;
            ImGui::PushID(id);
            ImGui::BeginGroup();
            const ImVec2 rowStart = ImGui::GetCursorScreenPos();
            const float rowHeight = arctic_controls::Grid(arctic_controls::RowUnits());
            const float labelSize = arctic_controls::BodyFontSize();
            ImGui::PushFont(ImGui::GetFont(), labelSize);
            ImGui::SetCursorScreenPos({rowStart.x + (expandable ? arctic_ui::AccordionIndent() : 0.f),
                                       rowStart.y + (rowHeight - ImGui::GetFontSize()) * .5f});
            ImGui::TextUnformatted(display ? display : title);
            ImGui::SameLine();
            const ImVec2 rowAt = ImGui::GetCursorScreenPos();
            const float colourWidth = arctic_controls::Grid(ui::VALUE_W + ui::DOTS_W + ui::SWATCH_W + 3 * ui::DOT_GAP);
            const float moreWidth = colour     ? colourWidth
                                    : showMore ? arctic_controls::Grid(ui::DOTS_W + ui::DOT_GAP)
                                               : 0.f;
            const float remaining = ImGui::GetContentRegionAvail().x;
            const float preferredWidth =
                colour ? arctic_controls::Grid(ui::CTRL_W) * .60f : arctic_controls::Grid(ui::CTRL_W);
            const float width = std::max(1.f, std::min(preferredWidth, remaining - moreWidth));
            const float height = arctic_ui::DropdownHeight();
            const ImVec2 at(rowAt.x + remaining - width, rowStart.y + (rowHeight - height) * .5f);
            ImGui::SetCursorScreenPos(at);
            if (arctic_ui::DropdownButton("##select", options[value], width, scale))
                ImGui::OpenPopup("##options");
            const float controlsY = at.y + (height - arctic_controls::Grid(ui::SWATCH_H)) * .5f;
            if (colour) {
                const ImVec2 pickerAt{at.x - arctic_controls::Grid(ui::DOT_GAP), controlsY};
                if (arctic_ui::ColourControls("##colour", pickerAt, *colour, scale)) {
                    editedColour = colour;
                    editedColourEnabled = nullptr;
                    editedColourTitle = title;
                    editedColourPopupPos = pickerAt;
                    openColourPicker = true;
                }
            } else if (showMore && arctic_ui::MoreButton("##more", {at.x - moreWidth, controlsY}, scale)) {
                ImGui::OpenPopup("##options");
            }
            if (arctic_ui::BeginDropdownPopup("##options", at, width, height, scale)) {
                ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(.5f, .5f));
                for (int n = 0; n < count; ++n)
                    if (ImGui::Selectable(options[n], n == value, 0, ImVec2(0, 24 * scale))) {
                        value = n;
                        profileSaved = false;
                    }
                ImGui::PopStyleVar();
                arctic_ui::EndDropdownPopup();
            }
            ImGui::SetCursorScreenPos(rowStart);
            ImGui::Dummy({0.f, std::max(0.f, rowHeight - ImGui::GetStyle().ItemSpacing.y)});
            ImGui::PopFont();
            ImGui::EndGroup();
            reveal(title);
            ImGui::PopID();
        };
        if(FILE*_bf=fopen("C:/Users/Owner/Documents/Cheating/bc.log","a")){fprintf(_bf,"before-search tab=%d\n",activeTab);fclose(_bf);} { if(FILE*p=fopen("C:/Users/Owner/Documents/Cheating/bc2.log","a")){fputs("STAG-presearch\n",p);fclose(p);} } if (settingsSearch[0]) {
                MenuStackProbe("search");
            beginCard("##menuSearchResults", "Entire menu", -1);
            if (searchResponse.results.empty()) {
                ImGui::TextDisabled("No matches. Search Aimbot, Visuals, World, Radar, Misc, Players or Skins.");
            } else {
                ImGui::TextDisabled("%d features  |  %d weapons and skins. Click a result or press Enter.",
                                    searchResponse.features, searchResponse.catalogue);
                ImGui::Separator();
                // Clip the complete index to visible rows: large skin searches
                // no longer draw 200 off-screen widgets each frame.
                const float rowHeight = 46.f * scale;
                const float rowSpacing = ImGui::GetStyle().ItemSpacing.y;
                ImGuiListClipper resultClipper;
                resultClipper.Begin(static_cast<int>(searchResponse.results.size()), rowHeight + rowSpacing);
                bool navigated = false;
                while (resultClipper.Step() && !navigated) {
                    for (int i = resultClipper.DisplayStart; i < resultClipper.DisplayEnd; ++i) {
                        const auto& result = searchResponse.results[i];
                        ImGui::PushID(i);
                        const ImVec2 at = ImGui::GetCursorScreenPos();
                        const bool selected = ImGui::Selectable("##result", false, 0, ImVec2(0, rowHeight));
                        ImDrawList* list = ImGui::GetWindowDrawList();
                        arctic_ui::Text(list, ImGui::GetFont(), 14.f * scale, {at.x + 10.f * scale, at.y + 5.f * scale},
                                        ThemeText(), result.label.c_str());
                        const std::string path = std::string(tabs[result.tab]) + "  /  " + result.section;
                        arctic_ui::Text(list, ImGui::GetFont(), 11.f * scale,
                                        {at.x + 10.f * scale, at.y + 26.f * scale}, ThemeMuted(), path.c_str());
                        if (ImGui::IsItemHovered()) {
                            list->AddLine({at.x + 1.f, at.y + 4.f * scale},
                                          {at.x + 1.f, at.y + rowHeight - 4.f * scale},
                                          ImGui::GetColorU32(arctic_theme::Accent()), 2.f * scale);
                        }
                        ImGui::PopID();
                        if (selected) {
                            // Copy before navigation clears the search buffer.
                            const MenuSearchResult chosen = result;
#if defined(ARCTIC_STANDALONE_PREVIEW) && !defined(_WIN32)
                            profileSection = -1;
#endif
                            NavigateSearchResult(chosen);
                            cachedSearch.clear();
                            navigated = true;
                            break;
                        }
                    }
                }
                if (searchResponse.total > int(searchResponse.results.size()))
                    ImGui::TextDisabled("Showing 200 results. Type more to refine your search.");
            }
            endCard();
#if defined(ARCTIC_STANDALONE_PREVIEW) && !defined(_WIN32)
        } else if (profileSection >= 0) {
            const float unit = arctic_controls::layoutScale;
            const float gap = arctic_controls::LayoutGrid(ui::CARD_GUTTER);
            const float left = p(contentLeft, 0).x;
            const float right = p(contentRight, 0).x;
            const float width = (right - left - gap) * .5f;
            const float rightColumn = right - width;
            const float tabTop = p(0, 174).y;
            const float tabBottom = tabTop + 45.f * unit;
            if (arctic_tabs::Button("Appearance", arctic_tabs::Icon::Appearance, {left, tabTop},
                    {left + width, tabBottom}, profileSection == 0, settingsLeft[0], unit))
                openProfile(0);
            if (arctic_tabs::Button("Config", arctic_tabs::Icon::Profiles, {rightColumn, tabTop},
                    {right, tabBottom}, profileSection == 1, settingsLeft[0], unit))
                openProfile(1);

            const float top = tabBottom + 25.f * unit;
            const float height = std::max(1.f, p(0, contentBottom).y - top);
            const float interfaceHeight = (height - gap) * .47f;
            const auto beginProfileCard = [&](const char* id, const char* title, float x, float y, float h) {
                const float padding = arctic_controls::LayoutGrid(ui::CARD_PAD);
                ImGui::SetCursorScreenPos({x, y});
                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {padding, padding});
                ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, appearance::Round(9.f) * unit);
                const bool visibleCard = ImGui::BeginChild(id, {width, h},
                    ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding);
                ImGui::PopStyleVar(2);
                if (visibleCard) {
                    const auto at = ImGui::GetCursorScreenPos();
                    auto* cardDraw = ImGui::GetWindowDrawList();
                    cardDraw->AddRectFilled(at, {at.x + 3.f * unit, at.y + 19.f * unit}, ImGui::GetColorU32(arctic_theme::Accent()));
                    arctic_ui::Text(cardDraw, ImGui::GetFont(), 18.f * unit, {at.x + 11.f * unit, at.y},
                                    ThemeText(), title);
                    cardDraw->AddLine({at.x, at.y + 26.f * unit},
                                      {at.x + ImGui::GetContentRegionAvail().x, at.y + 26.f * unit}, border);
                    ImGui::SetCursorScreenPos({at.x, at.y + 34.f * unit});
                }
                return visibleCard;
            };
            const auto endProfileCard = [&] { arctic_ui::ScrollEndShadow(unit); ImGui::EndChild(); };
            if (profileSection == 0) {
                if (beginProfileCard("##profileSurface", "Colour & surface", left, top, height) &&
                    colour_surface::Draw(appearance::options, arctic_theme::MenuColour(), unit, [](const char*) {}))
                    profileSaved = false;
                endProfileCard();
            } else {
                arctic_settings::PanelContext context{};
                context.scale = unit;
                context.stopRequested = stopRequested;
                context.beginCard = [&](const char* id, const char* title, int, int, int) {
                    return beginProfileCard(id, title, left, top, height);
                };
                context.endCard = endProfileCard;
                context.reveal = [](const char*) {};
                context.renderSession = false;
                arctic_settings::Render(context);
            }
            if (beginProfileCard("##profileInterface", "Interface", rightColumn, top, interfaceHeight))
                check("profileAnimations", "Menu animations", settingsLeft[0]);
            endProfileCard();
            if (beginProfileCard("##profileSession", "Session", rightColumn, top + interfaceHeight + gap,
                                 height - interfaceHeight - gap)) {
                ImGui::TextWrapped("Hide Arctic Internal. Use Show Menu to reopen it.");
                ImGui::Dummy({0, arctic_controls::Grid(ui::ROW_GAP)});
                ImGui::PushStyleColor(ImGuiCol_Button, arctic_theme::Tone(arctic_theme::Accent(), .52f));
                if (arctic_ui::Button("Hide menu", {-1, arctic_ui::DropdownHeight()}))
                    *visible = false;
                ImGui::PopStyleColor();
            }
            endProfileCard();
#endif
        } else if (activeTab == 6) {
                MenuStackProbe("tab-6");
            // Player List: independent of the ESP master toggle.
            const auto players = player_list::Players();
            static char playerSearch[64] = {};
            static int playerSort = 0;
            auto& selectedRow = arctic::lazyStatic<std::string>();
            const ImVec4 playerAccent = arctic_theme::Accent();
            const auto tint = [&](float opacity) {
                return ImGui::GetColorU32(arctic_theme::Tone(playerAccent, 1.f, opacity));
            };
            auto rowKey = [](const auto& entry) {
                return entry.steamId ? std::to_string(entry.steamId) : "pawn-" + std::to_string(entry.pawnHandle);
            };
            // Selection is keyed on the row itself: a build without
            // m_steamID still has to be browsable.
            const bool selectionPresent = std::any_of(players.begin(), players.end(),
                                                      [&](const auto& entry) { return rowKey(entry) == selectedRow; });
            if (!selectionPresent)
                selectedRow = players.empty() ? std::string{} : rowKey(players.front());

            const bool rosterVisible = beginCard("##livePlayerRoster", "Connected players", 0);
            if (rosterVisible) {
                if (players.empty()) {
                    ImGui::TextDisabled("Waiting for a live CS2 match...");
                } else {
                    auto roster = players;
                    const auto connected = players.size();
                    const auto ct = std::count_if(players.begin(), players.end(),
                                                  [](const auto& entry) { return entry.team == 3; });
                    const auto t = std::count_if(players.begin(), players.end(),
                                                 [](const auto& entry) { return entry.team == 2; });
                    ImGui::TextDisabled("%zu connected   |   CT %td   |   T %td", connected, ct, t);
                    ImGui::Spacing();
                    ImGui::SetNextItemWidth(-1);
                    ImGui::InputTextWithHint("##playerSearch", "Search name or SteamID", playerSearch,
                                             sizeof(playerSearch));
                    ImGui::SetNextItemWidth(-1);
                    const char* sortOptions[] = {"Sort by name", "Group by team"};
                    ImGui::Combo("##playerSort", &playerSort, sortOptions, IM_ARRAYSIZE(sortOptions));
                    roster.erase(
                        std::remove_if(roster.begin(), roster.end(),
                                       [&](const auto& entry) {
                                           return !cs2_catalogue::ContainsInsensitive(entry.name, playerSearch) &&
                                                  (!entry.steamId || std::to_string(entry.steamId).find(playerSearch) ==
                                                                         std::string::npos);
                                       }),
                        roster.end());
                    std::sort(roster.begin(), roster.end(), [&](const auto& left, const auto& right) {
                        if (playerSort == 1 && left.team != right.team)
                            return left.team > right.team;
#ifdef _WIN32
                        const int comparison = _stricmp(left.name.c_str(), right.name.c_str());
#else
                            const int comparison = strcasecmp(left.name.c_str(), right.name.c_str());
#endif
                        if (comparison != 0)
                            return comparison < 0;
                        if (left.steamId != right.steamId)
                            return left.steamId < right.steamId;
                        return left.pawnHandle < right.pawnHandle;
                    });
                    if (roster.size() != connected)
                        ImGui::TextDisabled("%zu matching players", roster.size());
                    if (roster.empty())
                        ImGui::TextDisabled("No matching players.");
                    // Render rows directly inside the roster card. A nested zero-size
                    // BeginChild caused an extra child-window lifecycle to cross
                    // Player List navigation; the parent card is already scrollable.
                    {
                        ImGuiListClipper clipper;
                        clipper.Begin(static_cast<int>(roster.size()), 34.f * scale + ImGui::GetStyle().ItemSpacing.y);
                        while (clipper.Step()) {
                            for (int index = clipper.DisplayStart; index < clipper.DisplayEnd; ++index) {
                                const auto& entry = roster[index];
                                const std::string rowId = rowKey(entry);
                                ImGui::PushID(rowId.c_str());
                                const auto profile = player_stats::Get(entry.steamId, bool(entry.steamId));
                                const ImVec2 at = ImGui::GetCursorScreenPos();
                                const float rowH = 34.f * scale;
                                ImGui::PushStyleColor(ImGuiCol_Header, tint(.14f));
                                ImGui::PushStyleColor(ImGuiCol_HeaderHovered, tint(.20f));
                                ImGui::PushStyleColor(ImGuiCol_HeaderActive, tint(.27f));
                                ImGui::PushStyleVar(ImGuiStyleVar_SelectableRounding, appearance::Round(7.f) * scale);
                                if (ImGui::Selectable("##playerRow", rowId == selectedRow, 0, ImVec2(0, rowH)))
                                    selectedRow = rowId;
                                ImGui::PopStyleVar();
                                ImGui::PopStyleColor(3);
                                ImDrawList* list = ImGui::GetWindowDrawList();
                                const float right = ImGui::GetItemRectMax().x - 7.f * scale;
                                if (rowId == selectedRow)
                                    list->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), tint(.50f),
                                                  appearance::Round(7.f) * scale);
                                const ImVec2 iconMin(at.x + 5.f * scale, at.y + 3.f * scale);
                                const ImVec2 iconMax(iconMin.x + 28.f * scale, iconMin.y + 28.f * scale);
                                ImTextureID avatar = ImTextureID();
                                if (!profile.avatar.empty())
                                    avatar = catalogue_images::Get(profile.avatar.c_str());
                                if (avatar != ImTextureID()) {
                                    list->AddImageRounded(avatar, iconMin, iconMax, {0, 0}, {1, 1}, IM_COL32_WHITE,
                                                          5.f * scale);
                                } else {
                                    list->AddRectFilled(iconMin, iconMax,
                                                        ImGui::GetColorU32(arctic_theme::Surface(1.8f)),
                                                        appearance::Round(6.f) * scale);
                                    const char initials[] = {entry.name.empty() ? '?' : entry.name.front(), '\0'};
                                    arctic_ui::Text(list, ImVec2(iconMin.x + 9 * scale, iconMin.y + 5 * scale),
                                                    ImGui::GetColorU32(arctic_theme::Text()), initials);
                                }
                                const char* team = entry.team == 3 ? "CT" : entry.team == 2 ? "T" : "Unknown";
                                const float teamWidth = ImGui::CalcTextSize(team).x;
                                list->AddRectFilled({right - teamWidth - 8.f * scale, at.y + scale},
                                                    {right, at.y + 17.f * scale}, tint(.15f),
                                                    appearance::Round(4.f) * scale);
                                arctic_ui::Text(list, {right - teamWidth - 4.f * scale, at.y + scale}, ThemeText(),
                                                team);
                                const bool priority = player_list::Get(entry.steamId).prioritiseTarget;
                                const std::string health =
                                    std::to_string(entry.health) + " HP" + (priority ? "  |  Priority" : "");
                                const float healthLeft = right - ImGui::CalcTextSize(health.c_str()).x;
                                arctic_ui::Text(list, {healthLeft, at.y + 19.f * scale},
                                                priority ? tint(1.f) : ThemeMuted(), health.c_str());
                                const float left = at.x + 44.f * scale;
                                const float clipRight =
                                    std::max(left, std::min(healthLeft, right - teamWidth - 8.f * scale) - 5.f * scale);
                                const std::string identity =
                                    entry.steamId ? std::to_string(entry.steamId) : "SteamID unavailable";
                                list->PushClipRect({left, at.y}, {clipRight, at.y + rowH}, true);
                                arctic_ui::Text(list, {left, at.y + 3.f * scale}, ThemeText(), entry.name.c_str());
                                arctic_ui::Text(list, {left, at.y + 19.f * scale}, ThemeMuted(), identity.c_str());
                                list->PopClipRect();
                                ImGui::PopID();
                            }
                        }
                    }
                }
            }
            endCard();

            const bool controlsVisible = beginCard("##livePlayerControls", "Selected player", 1);
            if (controlsVisible) {
                const auto chosen = std::find_if(players.begin(), players.end(),
                                                 [&](const auto& entry) { return rowKey(entry) == selectedRow; });
                if (chosen == players.end()) {
                    ImGui::TextDisabled("Select a player from the list.");
                    bool only = player_list::OnlySelectedEsp();
                    if (check("onlySelectedEsp", "ESP: selected players only", only, nullptr, true))
                        player_list::SetOnlySelectedEsp(only);
                } else {
                    const auto steamId = chosen->steamId;
                    const std::string identity = steamId ? std::to_string(steamId) : "SteamID unavailable";
                    const auto profile = player_stats::Get(steamId);
                    const std::string steamUrl = "https://steamcommunity.com/profiles/" + identity;
                    const auto avatar =
                        profile.avatar.empty() ? ImTextureID() : catalogue_images::Get(profile.avatar.c_str());
                    const float side = 50.f * scale;
                    const ImVec2 at = ImGui::GetCursorScreenPos();
                    const ImVec2 end(at.x + side, at.y + side);
                    auto* header = ImGui::GetWindowDrawList();
                    if (avatar != ImTextureID()) {
                        header->AddImageRounded(avatar, at, end, {0, 0}, {1, 1}, IM_COL32_WHITE,
                                                appearance::Round(7.f) * scale);
                    } else {
                        header->AddRectFilled(at, end, ImGui::GetColorU32(arctic_theme::Surface(1.8f)),
                                              appearance::Round(7.f) * scale);
                        const auto mark = ImGui::CalcTextSize("?");
                        arctic_ui::Text(header, {at.x + (side - mark.x) * .5f, at.y + (side - mark.y) * .5f},
                                        ThemeMuted(), "?");
                    }
                    header->AddRect(at, end, tint(.50f), appearance::Round(7.f) * scale);
                    ImGui::Dummy({side, side});
                    ImGui::SameLine();
                    ImGui::BeginGroup();
                    ImGui::PushFont(titleFont ? titleFont : ImGui::GetFont(), 15.f * scale);
                    ImGui::TextUnformatted(chosen->name.c_str());
                    ImGui::PopFont();
                    const char* team = chosen->team == 3 ? "CT" : chosen->team == 2 ? "T" : "Unknown";
                    ImGui::TextDisabled("%s  |  %d HP", team, chosen->health);
                    ImGui::TextDisabled("%s", identity.c_str());
                    if (steamId) {
                        ImGui::PushStyleColor(ImGuiCol_TextLink, playerAccent);
                        ImGui::TextLinkOpenURL("Steam profile", steamUrl.c_str());
                        ImGui::PopStyleColor();
                    }
                    ImGui::EndGroup();
                    ImGui::Spacing();

                    const char* details[] = {"Controls", "Visuals", "Stats"};
                    const float gap = ImGui::GetStyle().ItemSpacing.x;
                    const float buttonWidth = std::max(1.f, (ImGui::GetContentRegionAvail().x - 2.f * gap) / 3.f);
                    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, scale);
                    for (int i = 0; i < IM_ARRAYSIZE(details); ++i) {
                        if (i)
                            ImGui::SameLine();
                        const bool active = i == playerDetailTab;
                        ImGui::PushStyleColor(ImGuiCol_Button, active ? arctic_theme::Tone(playerAccent, 1.f, .16f)
                                                                      : arctic_theme::Button());
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, tint(.24f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonActive, tint(.30f));
                        ImGui::PushStyleColor(ImGuiCol_Border, active ? arctic_theme::Tone(playerAccent, 1.f, .52f)
                                                                      : arctic_theme::Border());
                        if (ImGui::Button(details[i], {buttonWidth, 28.f * scale}))
                            playerDetailTab = i;
                        ImGui::PopStyleColor(4);
                    }
                    ImGui::PopStyleVar();
                    ImGui::Spacing();

                    const float actionHeight = 28.f * scale;
                    const float bodyHeight = std::max(1.f, ImGui::GetContentRegionAvail().y - actionHeight -
                                                               ImGui::GetStyle().ItemSpacing.y);
                    ImGui::PushID(selectedRow.c_str());
                    // The Selected player card provides its own scrolling region.
                    // Keep the detail body in that card, not another BeginChild.
                    const float detailBodyTop = ImGui::GetCursorScreenPos().y;
                    {
                        if (playerDetailTab == 2 && !steamId) {
                            ImGui::TextDisabled("Public stats unavailable");
                        } else if (playerDetailTab == 2) {
                            const auto reputation = player_stats::GetReputation(steamId);
                            if (reputation.score >= 0)
                                ImGui::Text("Community reputation: %d/100%s", reputation.score,
                                            reputation.provisional ? " (provisional)" : "");
                            else
                                ImGui::TextDisabled("%s", reputation.attempted ? "Community reputation unavailable"
                                                                               : "Loading community reputation...");
                            if (!reputation.activeBanSources.empty() && ImGui::TreeNode("Active community bans")) {
                                for (const auto& source : reputation.activeBanSources)
                                    ImGui::BulletText("%s", source.c_str());
                                ImGui::TreePop();
                            }
                            if (reputation.premier > 0)
                                ImGui::TextDisabled("Premier rating: %d", reputation.premier);
                            ImGui::Spacing();
                            ImGui::TextDisabled("PUBLIC STATS  |  LEETIFY");
                            if (profile.loaded) {
                                if (reputation.premier < 0 && profile.premier >= 0)
                                    ImGui::Text("Premier rating: %d", profile.premier);
                                if (profile.aim >= 0.f)
                                    ImGui::Text("Aim rating: %.1f", profile.aim);
                                if (profile.preaim >= 0.f)
                                    ImGui::Text("Pre-aim: %.1f", profile.preaim);
                                if (profile.reactionMs >= 0.f)
                                    ImGui::Text("Reaction time: %.0f ms", profile.reactionMs);
                            } else
                                ImGui::TextDisabled("%s", profile.attempted ? "Public stats unavailable"
                                                                            : "Loading public stats...");
                        } else {
                            auto preference = player_list::Get(steamId);
                            if (playerDetailTab == 1) {
                                bool only = player_list::OnlySelectedEsp();
                                if (check("onlySelectedEsp", "ESP: selected players only", only, nullptr, true))
                                    player_list::SetOnlySelectedEsp(only);
                            }
                            ImGui::BeginDisabled(!steamId);
                            if (playerDetailTab == 0) {
                                if (check("ignoreTarget", "Ignore for targeting", preference.ignoreTarget, nullptr,
                                          true)) {
                                    if (preference.ignoreTarget)
                                        preference.prioritiseTarget = false;
                                    player_list::Set(steamId, preference);
                                }
                                if (check("prioritiseTarget", "Prioritise for targeting", preference.prioritiseTarget,
                                          nullptr, true)) {
                                    if (preference.prioritiseTarget)
                                        preference.ignoreTarget = false;
                                    player_list::Set(steamId, preference);
                                }
                            }
                            if (check("selectedEsp", "Include in selected-only ESP", preference.selectedEsp, nullptr,
                                      true))
                                player_list::Set(steamId, preference);
                            if (check("hideEsp", "Hide this player from ESP", preference.hideEsp, nullptr, true))
                                player_list::Set(steamId, preference);
                            ImGui::EndDisabled();
                            if (playerDetailTab == 1)
                                ImGui::TextWrapped("Player tags use the global colours and styles in Visuals.");
                        }
                    }
                    const float detailBodyUsed = ImGui::GetCursorScreenPos().y - detailBodyTop;
                    if (detailBodyUsed < bodyHeight)
                        ImGui::Dummy(ImVec2(1.f, bodyHeight - detailBodyUsed));
                    const float actionWidth = std::max(1.f, ImGui::GetContentRegionAvail().x - 2.f * gap);
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, tint(.20f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, tint(.28f));
                    ImGui::BeginDisabled(!steamId);
                    if (arctic_ui::Button("Reset to Global", {actionWidth * .31f, actionHeight}))
                        player_list::Set(steamId, {});
                    ImGui::SameLine();
                    if (arctic_ui::Button("Copy SteamID", {actionWidth * .29f, actionHeight}))
                        ImGui::SetClipboardText(identity.c_str());
                    ImGui::SameLine();
                    if (arctic_ui::Button("Open Steam Profile", {actionWidth * .40f, actionHeight})) {
#ifdef _WIN32
                        ShellExecuteA(nullptr, "open", steamUrl.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#endif
                    }
                    ImGui::EndDisabled();
                    ImGui::PopStyleColor(2);
                    ImGui::PopID();
                }
            }
            endCard();
        } else if (activeTab == 0) { if(FILE*_bf=fopen("C:/Users/Owner/Documents/Cheating/bc.log","a")){fprintf(_bf,"enter-tab0\n");fclose(_bf);}
                MenuStackProbe("tab-0");
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, arctic_controls::BodySpacing(appearance::Density()));
            if (!aimProfiles.globalOverride)
                aimConfigScope = 0;
            const float pageHeight = contentBottom - panelTop;
            const auto wstackProbe = [&](const char* tag, int base) {
                const int now = ImGui::GetCurrentContext()->CurrentWindowStack.Size;
                if (FILE* f = std::fopen("C:/Users/Owner/Documents/Cheating/menu_stack.log", "a")) {
                    std::fprintf(f, "%s base=%d now=%d\n", tag, base, now);
                    std::fclose(f);
                }
            };            const int wstackBase = ImGui::GetCurrentContext()->CurrentWindowStack.Size;
            wstackProbe("tab0-open", wstackBase);
            ImGui::SetCursorScreenPos(p(contentLeft, panelTop));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
            ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 0.f);
            legitRevealPending = false;
            ImGui::SetNextWindowScroll({0.f, 0.f});
            if(FILE*_bf=fopen("C:/Users/Owner/Documents/Cheating/bc.log","a")){fprintf(_bf,"legitpage-begin\n");fclose(_bf);} ImGui::BeginChild("##legitPage", {settingsWidth * scale, pageHeight * scale}, 0,
                              ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar |
                                  ImGuiWindowFlags_NoScrollWithMouse);
            ImGui::PopStyleVar(2);
            auto aimSlider = [&](const char* id, const char* title, float& value, float min, float max,
                                 const char* format = "%.2f", bool searchable = true) {
                if (searchable && !matches(title))
                    return;
                char number[24];
                std::snprintf(number, sizeof(number), format, value);
                if (arctic_ui::ScalarRow(id, id, title, number, value, min, max, scale, ThemeText()))
                    profileSaved = false;
                if (searchable)
                    reveal(title);
            };
            auto drawAimMovement = [&] {
                auto& edit = aimConfigScope == 1 && aimProfiles.globalOverride &&
                                     aimProfiles.categories[aimConfigCategory].enabled
                                 ? aimProfiles.categories[aimConfigCategory].settings
                                 : aimProfiles.global;
                auto& aimSettings = edit.aim;
                const bool inherited = aimConfigScope == 1 && !aimProfiles.globalOverride;
                ImGui::BeginDisabled(inherited || !aimSettings.enabled);
                auto movementSlider = [&](const char* id, const char* label, float& value, float low, float high,
                                          const char* format) {
                    char formatted[32];
                    std::snprintf(formatted, sizeof(formatted), format, value);
                    const auto at = ImGui::GetCursorScreenPos();
                    ImGui::TextUnformatted(label);
                    if (arctic_ui::SliderValue(id, formatted, {arctic_controls::RightEdge(), at.y}, scale, ThemeText(),
                                               &value, low, high))
                        profileSaved = false;
                    // Fill the whole body width. GetContentRegionAvail already
                    // excludes the scrollbar when the body really scrolls, so no
                    // gutter is double-counted here.
                    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                    if (arctic_ui::SliderFloat(id, &value, low, high, scale))
                        profileSaved = false;
                };
                movementSlider("##humanisation", "Strength", aimSettings.humanisation, 0, 100, "%.0f%%");
                ImGui::Spacing();
                ImGui::TextDisabled("Presets");
                static const struct {
                    const char* name;
                    float h, o, w, t, s, d, l, sp, rj, ld, la;
                } presets[] = {{"Off", 0.f, 22.f, 0.f, .30f, 55.f, 15.f, 18.f, 900.f, 50.f, 75.f, 18.f},
                               {"Subtle", 30.f, 12.f, 5.f, .14f, 70.f, 8.f, 10.f, 1200.f, 30.f, 65.f, 14.f},
                               {"Natural", 60.f, 24.f, 9.f, .32f, 50.f, 15.f, 20.f, 800.f, 55.f, 80.f, 20.f},
                               {"Sloppy", 90.f, 42.f, 14.f, .55f, 30.f, 32.f, 35.f, 520.f, 80.f, 95.f, 26.f}};
                const float presetWidth = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * .5f;
                for (int i = 0; i < IM_ARRAYSIZE(presets); ++i) {
                    if (i % 2)
                        ImGui::SameLine();
                    ImGui::PushID(i);
                    if (arctic_ui::Button(presets[i].name, ImVec2(presetWidth, arctic_ui::DropdownHeight()))) {
                        const auto& p = presets[i];
                        aimSettings.humanisation = p.h;
                        aimSettings.overshoot = p.o;
                        aimSettings.whiff = p.w;
                        aimSettings.tremor = p.t;
                        aimSettings.settle = p.s;
                        aimSettings.deadzone = p.d;
                        aimSettings.pitchLooseness = p.l;
                        aimSettings.maxTurnSpeed = p.sp;
                        aimSettings.reactionJitter = p.rj;
                        aimSettings.leadScale = p.ld;
                        aimSettings.latency = p.la;
                        profileSaved = false;
                    }
                    ImGui::PopID();
                }
                ImGui::BeginDisabled(aimSettings.humanisation <= 0.f);
                movementSlider("##overshoot", "Overshoot", aimSettings.overshoot, 0, 60, "%.0f%%");
                movementSlider("##whiff", "First-shot whiff", aimSettings.whiff, 0, 100, "%.0f%%");
                movementSlider("##lead", "Lead", aimSettings.leadScale, 0, 150, "%.0f%%");
                movementSlider("##latency", "Latency", aimSettings.latency, 0, 200, "%.0f ms");
                movementSlider("##tremor", "Hand shake", aimSettings.tremor, 0, 1.5f, "%.2f deg");
                movementSlider("##settle", "Correction damping", aimSettings.settle, 0, 100, "%.0f%%");
                movementSlider("##deadzone", "Deadzone", aimSettings.deadzone, 2, 100, "%.2f");
                movementSlider("##pitchLooseness", "Pitch looseness", aimSettings.pitchLooseness, 0, 60, "%.0f%%");
                movementSlider("##maxTurnSpeed", "Max turn speed", aimSettings.maxTurnSpeed, 100, 2000, "%.0f deg/s");
                movementSlider("##reactionJitter", "Reaction jitter", aimSettings.reactionJitter, 0, 100, "%.0f%%");
                ImGui::EndDisabled();
                ImGui::EndDisabled();
            };
            auto panel = [&](const char* id, const char* title, int column, int row, auto render) {
                if (!beginCard(id, title, column, row, 2)) {
                    endCard();
                    return;
                }
                const auto& category = aimProfiles.categories[aimConfigCategory];
                const bool inherited = aimConfigScope == 1 && (!aimProfiles.globalOverride || !category.enabled);
                auto& edit = aimConfigScope == 1 && !inherited ? aimProfiles.categories[aimConfigCategory].settings
                                                               : aimProfiles.global;
                ImGui::BeginDisabled(inherited);
                render(edit);
                ImGui::EndDisabled();
                endCard();
            };
            panel("##aimGeneral", "Aimbot", 0, 0, [&](auto& edit) {
                auto& aimSettings = edit.aim;
                check("aimEnabled", "Enable Aimbot", aimSettings.enabled, nullptr, true);
                if (!aimSettings.enabled)
                    capturingAimKey = false;
                ImGui::BeginDisabled(!aimSettings.enabled);
                if (matches("Aim Key")) {
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted("Aim Key");
                    ImGui::SameLine();
                    const float controlWidth =
                        std::min(arctic_controls::Grid(ui::CTRL_W), ImGui::GetContentRegionAvail().x);
                    ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - controlWidth);
                    const char* keyText = capturingAimKey ? "Press a key..." : AimKeyName(aimSettings.key);
                    if (arctic_ui::Button(keyText,
                                          ImVec2(ImGui::GetContentRegionAvail().x, arctic_ui::DropdownHeight()))) {
                        capturingTriggerKey = false;
                        capturingAimKey = true;
                        aimCaptureFrame = ImGui::GetFrameCount();
                    }
                    reveal("Aim Key");
                }
                if (capturingAimKey && ImGui::GetFrameCount() > aimCaptureFrame + 1) {
                    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
                        capturingAimKey = false;
                    else
                        for (int key = ImGuiKey_NamedKey_BEGIN; key <= ImGuiKey_MouseX2; ++key) {
                            if (key >= ImGuiKey_GamepadStart && key < ImGuiKey_MouseLeft)
                                continue;
                            if (ImGui::IsKeyPressed(static_cast<ImGuiKey>(key), false)) {
                                aimSettings.key = static_cast<ImGuiKey>(key);
                                capturingAimKey = false;
                                capturingTriggerKey = false;
                                profileSaved = false;
                                break;
                            }
                        }
                }
                const char* aimModes[] = {"On Hold", "Toggle"};
                const char* bones[] = {"Head", "Neck", "Chest", "Stomach", "Pelvis"};
                select("aimMode", "Aim Mode", aimModes, 2, aimSettings.mode);
                if (matches("Hitboxes")) {
                    std::string selected;
                    for (int i = 0; i < IM_ARRAYSIZE(bones); ++i)
                        if (aimSettings.hitboxes & (1 << i)) {
                            if (!selected.empty())
                                selected += ", ";
                            selected += bones[i];
                        }
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted("Hitboxes");
                    ImGui::SameLine();
                    const float controlWidth =
                        std::min(arctic_controls::Grid(ui::CTRL_W), ImGui::GetContentRegionAvail().x);
                    ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - controlWidth);
                    const auto at = ImGui::GetCursorScreenPos();
                    const float width = ImGui::GetContentRegionAvail().x, height = arctic_ui::DropdownHeight();
                    const auto summary =
                        ImGui::CalcTextSize(selected.c_str()).x > width - 30 * scale
                            ? std::to_string(std::bitset<5>(aimSettings.hitboxes).count()) + " selected"
                            : selected;
                    if (arctic_ui::DropdownButton("aimHitboxes", summary.c_str(), width, scale))
                        ImGui::OpenPopup("##aimHitboxOptions");
                    openSearchedPopup("##aimHitboxOptions", {"Hitboxes"});
                    if (arctic_ui::BeginDropdownPopup("##aimHitboxOptions", at, width, height, scale)) {
                        ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(.5f, .5f));
                        for (int i = 0; i < IM_ARRAYSIZE(bones); ++i) {
                            const int flag = 1 << i;
                            ImGui::BeginDisabled(aimSettings.hitboxes == flag);
                            if (ImGui::Selectable(bones[i], (aimSettings.hitboxes & flag) != 0,
                                                  ImGuiSelectableFlags_NoAutoClosePopups, ImVec2(0, 24 * scale))) {
                                aimSettings.hitboxes ^= flag;
                                profileSaved = false;
                            }
                            ImGui::EndDisabled();
                        }
                        ImGui::PopStyleVar();
                        arctic_ui::EndDropdownPopup();
                    }
                    reveal("Hitboxes");
                }
                const char* hitboxPriorities[] = {"Nearest", "Head first", "Body first"};
                select("aimHitboxPriority", "Hitbox priority", hitboxPriorities, 3, aimSettings.hitboxPriority);
                check("aimLock", "Target Lock", aimSettings.targetLock);
                section("Filters & Tweaks");
                check("aimPlayers", "Target Players", aimSettings.players);
                check("aimEnemiesOnly", "Target Enemies Only", aimSettings.enemiesOnly);
                check("aimTeam", "Target Team", aimSettings.team);
                ImGui::EndDisabled();
            });
            wstackProbe("after-aimGeneral", wstackBase);
            panel("##legitSmoothing", "Smoothing & FOV", 1, 0, [&](auto& edit) {
                auto& aimSettings = edit.aim;
                ImGui::BeginDisabled(!aimSettings.enabled);
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + arctic_controls::Grid((ui::ROW_H - ui::TOGGLE_H) * .5f));
                aimSlider("##smoothness", "Smoothness", aimSettings.smoothness, 1, 10, "%.2f");
                ImGui::BeginDisabled(!aimSettings.targetLock);
                aimSlider("##aimSwitchMargin", "Target switch threshold", aimSettings.targetSwitchMargin, 0.f, 5.f,
                          "%.1f deg");
                ImGui::EndDisabled();
                if (matches("Reaction Delay")) {
                    char delay[24];
                    std::snprintf(delay, sizeof(delay), "%d ms", aimSettings.reactionDelay);
                    if (arctic_ui::ScalarRow("##reactionDelay", "reactionValue", "Reaction Delay", delay,
                                             aimSettings.reactionDelay, 0, 500, scale, ThemeText()))
                        profileSaved = false;
                    reveal("Reaction Delay");
                }
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
                aimSlider("##fov", "FOV", aimSettings.fov, 1, 180);
                check("aimFovRing", "Show FOV ring", aimSettings.showFovCircle);
                ImGui::EndDisabled();
            });
            wstackProbe("after-smoothing", wstackBase);
            panel("##legitRecoil", "Recoil Control", 1, 1, [&](auto& edit) {
                auto& aimSettings = edit.aim;
                ImGui::BeginDisabled(!aimSettings.enabled);
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + arctic_controls::Grid((ui::ROW_H - ui::TOGGLE_H) * .5f));
                if (matches("Aim movement")) {
                    if (searchPopupPending && activeTab == searchRevealTab && ImGui::GetTime() < searchHighlightUntil) {
                        const char* deep[] = {"Aim movement",
                                              "Strength",
                                              "Humanisation",
                                              "Off",
                                              "Subtle",
                                              "Natural",
                                              "Sloppy",
                                              "Overshoot",
                                              "First-shot whiff",
                                              "Lead",
                                              "Latency",
                                              "Hand shake",
                                              "Correction damping",
                                              "Deadzone",
                                              "Pitch looseness",
                                              "Max turn speed",
                                              "Reaction jitter"};
                        for (const char* label : deep)
                            if (searchRevealLabel == label) {
                                aimMovementOpen = true;
                                searchPopupPending = false;
                                break;
                            }
                    }
                    if (arctic_ui::Button(aimMovementOpen ? "Hide Aim movement" : "Aim movement",
                                          ImVec2(ImGui::GetContentRegionAvail().x, arctic_ui::DropdownHeight())))
                        aimMovementOpen = !aimMovementOpen;
                    reveal("Aim movement");
                }
                check("aimRecoilVisual", "Recoil visual", aimSettings.recoilVisual, &aimSettings.recoilVisualColour,
                      true);
                if (editedColour == &aimSettings.recoilVisualColour)
                    drawLiveColourPicker();
                check("aimRecoilControl", "Recoil control", aimSettings.recoilControl, nullptr, true);
                ImGui::BeginDisabled(!aimSettings.recoilControl);
                aimSlider("##recoilX", "Recoil X", aimSettings.recoilX, 0, 100, "%.0f%%");
                aimSlider("##recoilY", "Recoil Y", aimSettings.recoilY, 0, 100, "%.0f%%");
                ImGui::EndDisabled();
                ImGui::EndDisabled();
            });
            wstackProbe("after-recoil", wstackBase);
            panel("##triggerbot", "Triggerbot", -1, 2, [&](auto& edit) {
                auto& triggerSettings = edit.trigger;
                const char* aimModes[] = {"On Hold", "Toggle"};
                check("triggerEnabled", "Enable Triggerbot", triggerSettings.enabled, nullptr, true);
                if (!triggerSettings.enabled)
                    capturingTriggerKey = false;
                ImGui::BeginDisabled(!triggerSettings.enabled);
                if (matches("Trigger Key")) {
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted("Trigger Key");
                    ImGui::SameLine();
                    const float controlWidth =
                        std::min(arctic_controls::Grid(ui::CTRL_W), ImGui::GetContentRegionAvail().x);
                    ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - controlWidth);
                    ImGui::PushID("triggerKey");
                    if (arctic_ui::Button(capturingTriggerKey ? "Press a key..." : AimKeyName(triggerSettings.key),
                                          ImVec2(ImGui::GetContentRegionAvail().x, arctic_ui::DropdownHeight()))) {
                        capturingAimKey = false;
                        capturingTriggerKey = true;
                        triggerCaptureFrame = ImGui::GetFrameCount();
                    }
                    ImGui::PopID();
                    reveal("Trigger Key");
                }
                if (capturingTriggerKey && ImGui::GetFrameCount() > triggerCaptureFrame + 1) {
                    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
                        capturingTriggerKey = false;
                    else
                        for (int key = ImGuiKey_NamedKey_BEGIN; key <= ImGuiKey_MouseX2; ++key) {
                            if (key == ImGuiKey_MouseLeft || (key >= ImGuiKey_GamepadStart && key < ImGuiKey_MouseLeft))
                                continue;
                            if (ImGui::IsKeyPressed(static_cast<ImGuiKey>(key), false)) {
                                triggerSettings.key = static_cast<ImGuiKey>(key);
                                capturingTriggerKey = false;
                                profileSaved = false;
                                break;
                            }
                        }
                }
                select("triggerMode", "Trigger Mode", aimModes, 2, triggerSettings.mode);
                check("triggerHead", "Head Only", triggerSettings.headOnly);
                aimSlider("##triggerDelay", "Trigger Delay (ms)", triggerSettings.delay, 0, 500);
                aimSlider("##triggerChance", "Hit Chance (%)", triggerSettings.hitchance, 0, 100);
                ImGui::EndDisabled();
                const bool wallbangOpen = arctic_ui::AccordionTrigger(
                    "##wallbangAccordion", ImGui::GetCursorScreenPos(), ImGui::GetContentRegionAvail().x * .45f,
                    arctic_controls::Grid(arctic_controls::RowUnits()), scale);
                check("triggerSettings.wallbang", "Wallbang check", triggerSettings.wallbang, nullptr, false, true,
                      nullptr, true);
                arctic_ui::ExpandedOptions("##wallbangOptions", wallbangOpen, scale, [&] {
                    ImGui::BeginDisabled(!triggerSettings.wallbang);
                    aimSlider("##triggerSettings.wallThickness", "Max wall thickness", triggerSettings.wallThickness, 4,
                              80, "%.0f u");
                    ImGui::EndDisabled();
                });
            });

            ImGui::EndChild();
            wstackProbe("after-triggerbot", wstackBase);
            if (inlineAimMovementOpen) {
                const bool visible = beginCard("##aimMovementPanel", "Aim Movement", 2);
                if (visible)
                    drawAimMovement();
                endCard();
            }
            wstackProbe("after-movement", wstackBase);
            ImGui::PopStyleVar(); // Legit item spacing.
        } else if (activeTab == 2) {
                MenuStackProbe("tab-2");
            ImGui::SetCursorScreenPos(p(contentLeft, contentTop));
            const ImVec2 skinSize(contentWidth * scale, (contentBottom - contentTop) * scale);
            ImGui::BeginChild("##skinsBody", skinSize, 0,
                              ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                                  ImGuiWindowFlags_NoBackground);
            ImGui::PushFont(ImGui::GetFont(), arctic_controls::BodyFontSize());
            skin_changer::Render(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(),
                                 ImGui::GetContentRegionAvail(), scale, &profileSaved);
            ImGui::PopFont();
            ImGui::EndChild();
        } else if (activeTab == 1) {
                MenuStackProbe("tab-1");
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, arctic_controls::BodySpacing(appearance::Density()));
            ImGui::PushFont(ImGui::GetFont(), arctic_controls::BodyFontSize());
            auto drawVisualEffects = [&] {
                ImGui::BeginDisabled(!(espLeft[0] || espLeft[3]));
                check("healthBoxColour", "Health-based box colour", espHealthBoxColour, nullptr, true);
                check("softBoxGlow", "Soft box glow", espBoxGlow, nullptr, true);
                if (espBoxGlow) {
                    ImGui::TextUnformatted("Glow intensity");
                    ImGui::SetNextItemWidth(-1);
                    if (arctic_ui::SliderFloat("##boxGlowStrength", &espBoxGlowStrength, .1f, 1.f, scale))
                        profileSaved = false;
                }
                ImGui::EndDisabled();
            };
            struct VisualPanel {
                const char* id;
                const char* title;
                int column;
                std::function<void()> render;
            };
            auto drawPlayerIndicators = [&] {
                ImGui::BeginDisabled(!espEnabled);
                if (!matches("Distance label") && !matches("Snap lines") && !matches("Snap line style") &&
                    !matches("Defuse kit") && !matches("Player status"))
                    ImGui::Dummy(ImVec2(0, 0));
                check("distance", "Distance label", espExtras[3], &espPalette.distance);
                check("snap", "Snap lines", espExtras[0], &espPalette.snap);
                const char* snapStyles[] = {"Solid", "Dashed"};
                select("snapStyle", "Snap line style", snapStyles, 2, espSnapStyle, nullptr, false);
                const char* snapOrigins[] = {"Bottom", "Centre", "Top"};
                select("snapOrigin", "Snap line origin", snapOrigins, 3, espSnapOrigin, nullptr, false);
                ImGui::SeparatorText("Off-screen indicators");
                reveal("Off-screen indicators");
                check("offscreenArrows", "Off-screen arrows", espOffscreenArrows, &espPalette.offscreen, true);
                ImGui::BeginDisabled(!espOffscreenArrows);
                check("offscreenDistance", "Show distance", espOffscreenDistance, nullptr, true);
                ImGui::TextUnformatted("Arrow size");
                ImGui::SetNextItemWidth(-1);
                if (arctic_ui::SliderFloat("##offscreenArrowSize", &espOffscreenArrowSize, 8.f, 24.f, scale))
                    profileSaved = false;
                reveal("Arrow size");
                ImGui::EndDisabled();
                ImGui::EndDisabled();
            };
            auto drawPlayerChams = [&] {
                ImGui::BeginDisabled(!espEnabled);
                const char* chams[] = {"Off", "Flat", "Glow", "Metallic", "Matte", "Outlines"};
                constexpr int styles[] = {0, 1, 3, 5, 6, 8};
                int selection = 0;
                for (int i = 1; i < IM_ARRAYSIZE(styles); ++i)
                    if (styles[i] == chamsMode)
                        selection = i;
                select("chams", "Style", chams, IM_ARRAYSIZE(chams), selection, nullptr, false);
                chamsMode = styles[selection];
                check("visible", "Visible", chamsInView, &chamsVisible);
                check("occluded", "Behind walls", chamsBehindWalls, &chamsOccluded);
                ImGui::EndDisabled();
            };
            const VisualPanel panels[] = {
                {"##playerCard", "Player visuals", 0,
                 [&] {
                     check("master", "ESP enabled", espEnabled, nullptr, true);
                     ImGui::BeginDisabled(!espEnabled);
                     check("team", "Team check", espExtras[4]);
                     const auto revealOptions = [&](const char* label) {
                         return searchRevealTab == activeTab && searchRevealLabel == label &&
                                ImGui::GetTime() <= searchHighlightUntil;
                     };
                     const auto accordion = [&](const char* id, bool reveal = false) {
                         return arctic_ui::AccordionTrigger(id, ImGui::GetCursorScreenPos(),
                                                            ImGui::GetContentRegionAvail().x * .45f,
                                                            arctic_controls::Grid(arctic_controls::RowUnits()), scale, reveal);
                     };
                     bool boxEnabled = espLeft[0] || espLeft[3];
                     const bool boxOpen =
                         accordion("##boxAccordion", revealOptions("Box type") || revealOptions("Box style") ||
                                                         revealOptions("Box fill"));
                     check("box", "Box", boxEnabled, espLeft[3] ? &espPalette.box3d : &espPalette.box, false, true,
                           nullptr, true);
                     if (boxEnabled && !espLeft[0] && !espLeft[3])
                         espLeft[0] = true;
                     if (!boxEnabled)
                         espLeft[0] = espLeft[3] = false;
                     arctic_ui::ExpandedOptions("##boxOptions", boxOpen, scale, [&] {
                         ImGui::BeginDisabled(!boxEnabled);
                         int boxType = espLeft[3] ? 1 : 0;
                         const char* types[] = {"2D", "3D"};
                         select("boxType", "Box type", types, 2, boxType, nullptr, false);
                         if (boxEnabled) {
                             espLeft[0] = boxType == 0;
                             espLeft[3] = boxType == 1;
                         }
                         if (boxType == 0) {
                             const char* styles[] = {"Full", "Corners", "Rounded"};
                             select("boxStyle", "Box style", styles, 3, espBoxStyle, nullptr, false);
                         }
                         check("boxFill", "Box fill", espBoxFill);
                         ImGui::EndDisabled();
                     });
                     check("name", "Player name", espLeft[1], &espPalette.name);
                     const char* barStyles[] = {"Classic", "Gradient", "Segmented", "Dual"};
                     const bool healthOpen = accordion("##healthAccordion", revealOptions("Health bar style") ||
                                                                                revealOptions("Health bar values"));
                     check("health", "Health bar", espLeft[2], &espPalette.health, false, true, nullptr, true);
                     arctic_ui::ExpandedOptions("##healthOptions", healthOpen, scale, [&] {
                         select("barStyle", "Health bar style", barStyles, 4, espBarStyle, nullptr, false, "Bar style");
                         check("barValues", "Health bar values", espBarValues, nullptr, false, true, "Show values");
                     });
                     const bool armourOpen = accordion("##armourAccordion", revealOptions("Armour bar style") ||
                                                                                revealOptions("Armour bar values"));
                     check("armorBar", "Armour bar", espArmorBar, &espArmorColour, false, true, nullptr, true);
                     arctic_ui::ExpandedOptions("##armourOptions", armourOpen, scale, [&] {
                         select("barStyle", "Armour bar style", barStyles, 4, espArmorBarStyle, nullptr, false,
                                "Bar style");
                         check("barValues", "Armour bar values", espArmorBarValues, nullptr, false, true,
                               "Show values");
                     });
                     const bool weaponOpen = accordion("##weaponAccordion", revealOptions("Weapon badge accent"));
                     const char* weapons[] = {"Off", "Text", "Icons"};
                     select("weapon", "Weapon", weapons, 3, weaponLabelMode, &espPalette.weapon, true, nullptr, true);
                     espExtras[2] = weaponLabelMode != 0;
                     arctic_ui::ExpandedOptions("##weaponOptions", weaponOpen, scale, [&] {
                         colourRow("badgeAccent", "Weapon badge accent", espPalette.badgeAccent);
                         reveal("Weapon badge accent");
                     });
                     const bool skeletonOpen =
                         accordion("##skeletonAccordion",
                                   revealOptions("Skeleton thickness") || revealOptions("Skeleton joint dots"));
                     check("skeleton", "Skeleton", espExtras[1], &espPalette.skeleton, false, true, nullptr, true);
                     arctic_ui::ExpandedOptions("##skeletonOptions", skeletonOpen, scale, [&] {
                         ImGui::TextUnformatted("Thickness");
                         ImGui::SetNextItemWidth(-1);
                         if (arctic_ui::SliderFloat("##skeletonThickness", &espSkeletonThickness, .5f, 4.f, scale))
                             profileSaved = false;
                         reveal("Skeleton thickness");
                         ImGui::BeginDisabled(!espExtras[1]);
                         check("skeletonJoints", "Skeleton joint dots", espSkeletonJoints, &espPalette.joints, true);
                         ImGui::EndDisabled();
                     });
                     const bool viewOpen = accordion("##viewAccordion", revealOptions("View line length"));
                     check("viewDirection", "View direction", espViewDirection, &espViewDirectionColour, false, true,
                           nullptr, true);
                     arctic_ui::ExpandedOptions("##viewDirectionOptions", viewOpen, scale, [&] {
                         ImGui::TextUnformatted("Length");
                         ImGui::SetNextItemWidth(-1);
                         if (arctic_ui::SliderFloat("##viewLength", &espViewDirectionLength, 10.f, 200.f, scale))
                             profileSaved = false;
                         reveal("View line length");
                     });
                     const bool headOpen = accordion("##headAccordion", revealOptions("Head circle size"));
                     check("headCircle", "Head circle", espHeadCircle, &espHeadCircleColour, false, true, nullptr,
                           true);
                     arctic_ui::ExpandedOptions("##headSizeOptions", headOpen, scale, [&] {
                         ImGui::Text("Size  %.0f%%", espHeadCircleSize * 100.f);
                         ImGui::SetNextItemWidth(-1);
                         if (arctic_ui::SliderFloat("##headCircleSize", &espHeadCircleSize, .5f, 2.f, scale))
                             profileSaved = false;
                         reveal("Head circle size");
                     });

                     ImGui::EndDisabled();
                 }},
                {"##espMisc", "Player details", 1,
                 [&] {
                     ImGui::BeginDisabled(!espEnabled);
                     const bool glowOpen = arctic_ui::AccordionTrigger("##glowAccordion", ImGui::GetCursorScreenPos(),
                                                                       ImGui::GetContentRegionAvail().x * .45f,
                                                                       arctic_controls::Grid(arctic_controls::RowUnits()), scale);
                     check("studioGlowEnabled", "Player glow", studioGlow.enabled, &studioGlow.visible, true, false,
                           nullptr, true);
                     arctic_ui::ExpandedOptions("##glowOptions", glowOpen, scale, [&] {
                         auto previewSlider = [&](const char* id, const char* title, float& value, float min, float max,
                                                  const char* format) {
                             ImGui::PushFont(ImGui::GetFont(), arctic_controls::BodyFontSize());
                             const ImVec2 rowStart = ImGui::GetCursorScreenPos();
                             const float right = rowStart.x + ImGui::GetContentRegionAvail().x;
                             ImGui::TextUnformatted(title);
                             const ImVec2 labelAt = ImGui::GetItemRectMin();
                             char number[24];
                             std::snprintf(number, sizeof(number), format, value);
                             arctic_ui::SliderValue(number, {right, labelAt.y}, scale, ThemeText());
                             ImGui::SetNextItemWidth(-1);
                             arctic_ui::SliderFloat(id, &value, min, max, scale);
                             ImGui::PopFont();
                         };
                         previewSlider("##studioGlowDistance", "Glow distance", studioGlow.distance, 0.f, 150.f,
                                       "%.0f m");
                         previewSlider("##studioGlowIntensity", "Glow intensity", studioGlow.intensity, 0.f, 1.f,
                                       "%.2f");
                     });
                     check("defuseKit", "Defuse kit", espDetails[2], &espPalette.details[2]);
                     check("playerStatus", "Player status", espPlayerStatus, &espPlayerStatusColour);
                     check("ammoCount", "Ammo count", espAmmoCount, &espPalette.weapon);
                     if (espPlayerStatus) {
                         const auto at = ImGui::GetCursorScreenPos();
                         const float width = ImGui::GetContentRegionAvail().x, height = arctic_ui::DropdownHeight();
                         if (arctic_ui::DropdownButton("playerFlags", "Status flags", width, scale))
                             ImGui::OpenPopup("##playerFlags");
                         openSearchedPopup("##playerFlags",
                                           {"Scoped flag", "Defusing flag", "Reloading flag", "Flashed flag"});
                         if (arctic_ui::BeginDropdownPopup("##playerFlags", at, width, height, scale)) {
                             check("statusScoped", "Scoped flag", espStatusScoped);
                             check("statusDefusing", "Defusing flag", espStatusDefusing);
                             check("statusReloading", "Reloading flag", espStatusReloading);
                             check("statusFlashed", "Flashed flag", espStatusFlashed);
                             arctic_ui::EndDropdownPopup();
                         }
                     }
                     {
                         const auto at = ImGui::GetCursorScreenPos();
                         const float width = ImGui::GetContentRegionAvail().x, height = arctic_ui::DropdownHeight();
                         if (arctic_ui::DropdownButton("playerIndicators", "Player indicators", width, scale))
                             ImGui::OpenPopup("##playerIndicators");
                         openSearchedPopup("##playerIndicators", {"Distance label", "Snap lines", "Snap line style",
                                                                  "Snap line origin", "Off-screen indicators",
                                                                  "Off-screen arrows", "Show distance", "Arrow size"});
                         if (arctic_ui::BeginDropdownPopup("##playerIndicators", at, width, height, scale)) {
                             drawPlayerIndicators();
                             arctic_ui::EndDropdownPopup();
                         }
                     }

                     ImGui::EndDisabled();
                 }},
                {"##espChams", "Chams", 1, [&] { drawPlayerChams(); }},
            };
            auto show = [&](const VisualPanel&) { return child == arctic_sidebar::Players; };
            int counts[2]{}, positions[2]{};
            for (const auto& panel : panels)
                if (show(panel))
                    ++counts[panel.column];
            // Player cards divide the available space automatically.
            for (const auto& panel : panels) {
                if (!show(panel))
                    continue;
                const int column = child == arctic_sidebar::Effects ? 0 : panel.column;
                beginCard(panel.id, panel.title, (counts[0] && counts[1]) ? column : -1, positions[column]++,
                          counts[column]);
                panel.render();
                endCard();
            }
            if (child == arctic_sidebar::Effects) {
                beginCard("##effectsCard", "Visual effects", 0, 0, 1);
                if (arctic_ui::Button("Match theme menu", ImVec2(-1, arctic_ui::DropdownHeight()))) {
                    ApplyEspTheme(arctic_theme::MenuColour());
                    espPalette.world[0] = EspTone(arctic_theme::MenuColour(), .56f);
                    profileSaved = false;
                }
                reveal("Match theme menu");
                ImGui::BeginDisabled(!espEnabled);
                drawVisualEffects();
                ImGui::EndDisabled();
                endCard();
                beginCard("##soulCard", "Soul effect", 0, 1, 1);
                check("soulEnabled", "Soul effect", arctic::souls::settings.enabled, nullptr, true);
                ImGui::BeginDisabled(!arctic::souls::settings.enabled);
                check("soulDissolve", "Dissolve corpse", arctic::souls::settings.dissolve, nullptr, true);
                check("soulWisps", "Rising wisps", arctic::souls::settings.wisps, nullptr, true);
                check("soulOnlyKills", "Only my kills", arctic::souls::settings.onlyMyKills, nullptr, true);
                {
                    static ImVec4 soulColour = ImVec4(0.62f, 0.78f, 1.00f, 1.0f);
                    colourRow("soulColour", "Soul colour", soulColour);
                    if (editedColour == &soulColour)
                        drawLiveColourPicker();
                    arctic::souls::settings.color[0] = soulColour.x;
                    arctic::souls::settings.color[1] = soulColour.y;
                    arctic::souls::settings.color[2] = soulColour.z;
                }
                {
                    const int n = arctic::souls::PresetCount();
                    const char* names[8]{};
                    for (int i = 0; i < n && i < 8; ++i)
                        names[i] = arctic::souls::PresetName(i);
                    int preset = arctic::souls::settings.particlePreset;
                    const int before = preset;
                    select("soulPreset", "Particle", names, n, preset);
                    if (preset != before)
                        arctic::souls::SetParticlePreset(preset);
                }
                ImGui::TextDisabled("%s", arctic::souls::Status());
                ImGui::EndDisabled();
                endCard();
                beginCard("##soundCard", "Sound ESP", 1, 0, 1);
                check("soundEsp", "Sound ESP", soundSettings.enabled, nullptr, true, true, "Enable Sound ESP");
                ImGui::BeginDisabled(!soundSettings.enabled);
                check("soundEnemies", "Enemies", soundSettings.enemies, &soundSettings.enemyColour);
                check("soundFriendly", "Teammates", soundSettings.friendly, &soundSettings.friendlyColour);
                check("soundTeammatesEnemies", "Colour teammates as enemies", soundSettings.teammatesEnemies);
                char soundRange[24];
                std::snprintf(soundRange, sizeof(soundRange), "%.0f m", soundSettings.maxDistance);
                if (arctic_ui::ScalarRow("##soundRange", "##soundRange", "Range", soundRange, soundSettings.maxDistance,
                                         200.f, 4000.f, scale, ThemeText()))
                    profileSaved = false;
                reveal("Range");
                check("soundDim", "Dim when occluded", soundSettings.dimOccluded);
                reveal("Dim when occluded");
                if (!bsp_trace::Ready())
                    ImGui::TextDisabled("Map geometry unavailable");
                ImGui::EndDisabled();
                endCard();
            }
            if (child == arctic_sidebar::View) {
                beginCard("##viewCamera", "Camera & crosshair", 0);
                const char* crosshairStyles[] = {"Off", "Dot", "Cross", "Ring"};
                const bool crosshairOpen = arctic_ui::AccordionTrigger(
                    "##crosshairAccordion", ImGui::GetCursorScreenPos(), ImGui::GetContentRegionAvail().x * .45f,
                    arctic_controls::Grid(arctic_controls::RowUnits()), scale,
                    searchRevealTab == activeTab && ImGui::GetTime() <= searchHighlightUntil &&
                        (searchRevealLabel == "Crosshair size" || searchRevealLabel == "Crosshair thickness"));
                select("customCrosshair", "Custom crosshair", crosshairStyles, IM_ARRAYSIZE(crosshairStyles),
                       miscCrosshair, &miscCrosshairColour, true, nullptr, true);
                arctic_ui::ExpandedOptions("##crosshairSettings", crosshairOpen, scale, [&] {
                    if (matches("Crosshair size")) {
                        ImGui::Text("Crosshair size  %.1f px", miscCrosshairSize);
                        ImGui::SetNextItemWidth(-1);
                        if (arctic_ui::SliderFloat("##crosshairSize", &miscCrosshairSize, 2.f, 16.f, scale))
                            profileSaved = false;
                        reveal("Crosshair size");
                    }
                    if (matches("Crosshair thickness")) {
                        ImGui::Text("Crosshair thickness  %.1f px", miscCrosshairThickness);
                        ImGui::SetNextItemWidth(-1);
                        if (arctic_ui::SliderFloat("##crosshairThickness", &miscCrosshairThickness, .5f, 4.f, scale))
                            profileSaved = false;
                        reveal("Crosshair thickness");
                    }
                });
                if (matches("Camera options") || matches("FOV Changer") || matches("Camera FOV") ||
                    matches("Third Person") || matches("Third Person Key") || matches("Override scope") ||
                    matches("Override scope Key") ||
                    (searchPopupPending && searchRevealTab == activeTab &&
                     (searchRevealLabel == "Camera options" || searchRevealLabel == "FOV Changer" ||
                      searchRevealLabel == "Camera FOV" || searchRevealLabel == "Third Person" ||
                      searchRevealLabel == "Third Person Key" || searchRevealLabel == "Override scope" ||
                      searchRevealLabel == "Override scope Key"))) {
                    const auto at = ImGui::GetCursorScreenPos();
                    const float width = ImGui::GetContentRegionAvail().x, height = arctic_ui::DropdownHeight();
                    if (arctic_ui::DropdownButton("cameraOptions", "Camera options", width, scale))
                        ImGui::OpenPopup("##miscCamera");
                    openSearchedPopup("##miscCamera", {"Camera options", "FOV Changer", "Camera FOV", "Third Person",
                                                       "Third Person Key", "Override scope", "Override scope Key"});
                    if (arctic_ui::BeginDropdownPopup("##miscCamera", at, width, height, scale)) {
                        check("cameraFovEnabled", "FOV Changer", miscFovEnabled, nullptr, true);
                        reveal("FOV Changer");
                        ImGui::BeginDisabled(!miscFovEnabled);
                        char degrees[24];
                        std::snprintf(degrees, sizeof(degrees), "%.0f deg", miscCameraFov);
                        if (arctic_ui::ScalarRow("##cameraFov", "##cameraFov", "Camera FOV", degrees, miscCameraFov,
                                                 20.f, 160.f, scale, ThemeText()))
                            profileSaved = false;
                        ImGui::EndDisabled();
                        reveal("Camera FOV");
                        // Use the same switch and key-button geometry as the other menu controls.
                        static int cameraCapture = 0;
                        static int captureFrame = 0;
                        static std::array<bool, 256> previousKeys{};
#ifdef _WIN32
                        auto keyName = [](int key) -> std::string {
                            switch (key) {
                            case 0:
                                return "None";
                            case VK_LBUTTON:
                                return "Mouse 1";
                            case VK_RBUTTON:
                                return "Mouse 2";
                            case VK_MBUTTON:
                                return "Mouse 3";
                            case VK_XBUTTON1:
                                return "Mouse 4";
                            case VK_XBUTTON2:
                                return "Mouse 5";
                            default:
                                break;
                            }
                            if (key >= VK_F1 && key <= VK_F24)
                                return "F" + std::to_string(key - VK_F1 + 1);
                            const UINT scan = MapVirtualKeyW(static_cast<UINT>(key), MAPVK_VK_TO_VSC_EX);
                            const LONG param =
                                static_cast<LONG>((scan & 0xffu) << 16) | ((scan & 0xff00u) ? (1L << 24) : 0);
                            char name[64]{};
                            if (GetKeyNameTextA(param, name, sizeof(name)) > 0)
                                return name;
                            return "Key " + std::to_string(key);
                        };
                        auto keyDown = [](int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; };
#else
                        static bool previewScope = false;
                        static int previewThirdKey = ImGuiKey_F7, previewScopeKey = ImGuiKey_F8;
                        auto keyName = [](int key) -> std::string {
                            return key == ImGuiKey_None ? "None" : AimKeyName(static_cast<ImGuiKey>(key));
                        };
#endif
                        auto cameraKeyRow = [&](int target, const char* title, int key, auto setKey) {
                            ImGui::PushID(target);
                            ImGui::AlignTextToFramePadding();
                            ImGui::TextUnformatted(title);
                            ImGui::SameLine();
                            const float controlWidth =
                                std::min(arctic_controls::Grid(ui::CTRL_W), ImGui::GetContentRegionAvail().x);
                            ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - controlWidth);
                            const std::string label = cameraCapture == target ? "Press a key..." : keyName(key);
                            if (arctic_ui::Button(label.c_str(), ImVec2(ImGui::GetContentRegionAvail().x,
                                                                        arctic_ui::DropdownHeight()))) {
                                capturingAimKey = capturingTriggerKey = false;
                                cameraCapture = target;
                                captureFrame = ImGui::GetFrameCount();
#ifdef _WIN32
                                for (int k = 1; k < 256; ++k)
                                    previousKeys[k] = keyDown(k);
#endif
                            }
                            ImGui::PopID();
                            reveal(title);
                            if (cameraCapture != target || ImGui::GetFrameCount() <= captureFrame + 1)
                                return;
                            if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
                                cameraCapture = 0;
                                return;
                            }
#ifdef _WIN32
                            int chosen = 0;
                            for (int k = 1; k < 255; ++k) {
                                const bool down = keyDown(k);
                                const bool valid = k == VK_LBUTTON || k == VK_RBUTTON || k == VK_MBUTTON ||
                                                   k == VK_XBUTTON1 || k == VK_XBUTTON2 || k >= VK_BACK;
                                if (!chosen && valid && k != VK_ESCAPE && k != VK_INSERT && down && !previousKeys[k])
                                    chosen = k;
                                previousKeys[k] = down;
                            }
#else
                            int chosen = 0;
                            for (int k = ImGuiKey_NamedKey_BEGIN; k <= ImGuiKey_MouseX2; ++k) {
                                if ((k >= ImGuiKey_GamepadStart && k < ImGuiKey_MouseLeft) || k == ImGuiKey_Escape ||
                                    k == ImGuiKey_Insert)
                                    continue;
                                if (ImGui::IsKeyPressed(static_cast<ImGuiKey>(k), false)) {
                                    chosen = k;
                                    break;
                                }
                            }
#endif
                            if (chosen) {
                                setKey(chosen);
                                cameraCapture = 0;
                            }
                        };
                        check("cameraThirdPerson", "Third Person", miscThirdPerson, nullptr, true);
#ifdef _WIN32
                        cameraKeyRow(1, "Third Person Key", camera_runtime::ToggleKey(),
                                     [](int key) { camera_runtime::SetToggleKey(key); });
                        bool scopeOn = camera_runtime::OverrideScope();
                        if (check("cameraOverrideScope", "Override scope", scopeOn, nullptr, true, false))
                            camera_runtime::SetOverrideScope(scopeOn);
                        cameraKeyRow(2, "Override scope Key", camera_runtime::ScopeKey(),
                                     [](int key) { camera_runtime::SetScopeKey(key); });
#else
                        cameraKeyRow(1, "Third Person Key", previewThirdKey, [](int key) { previewThirdKey = key; });
                        check("cameraOverrideScope", "Override scope", previewScope, nullptr, true, false);
                        cameraKeyRow(2, "Override scope Key", previewScopeKey, [](int key) { previewScopeKey = key; });
#endif
                        reveal("Third Person");
                        if (miscFovEnabled || miscThirdPerson)
                            ImGui::TextWrapped("%s", arctic_menu::miscCameraStatus.load(std::memory_order_relaxed));
                        arctic_ui::EndDropdownPopup();
                    }
                    reveal("Camera options");
                }
                endCard();
                beginCard("##viewRadar", "Radar", 1);
                check("nativeRadar", "In-game radar", nativeRadarEnabled);
                check("browserRadar", "Live browser radar", miscBrowserRadar);
#ifdef _WIN32
                ImGui::BeginDisabled(!miscBrowserRadar);
                if (arctic_ui::Button("Open live radar", ImVec2(-1, 0))) {
                    const auto url = Gsi().RadarUrl();
                    if (!url.empty())
                        ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                }
                ImGui::EndDisabled();
#endif
                endCard();
            if (false) { // ARCTIC-REMOVED-LINEUPS
                beginCard("##worldLineups", "Grenade lineups", 0, 2, 3);
                static char lineupNameBuf[48] = "";
                static int lineupTypeIdx = 0;
                static const char* kGrenadeTypes[] = {"Smoke", "Flash", "HE", "Molotov", "Incendiary", "Decoy"};
                // CS2 item definition indices, so the stored value feeds FromDefinitionIndex.
                static const int kGrenadeIds[] = {44, 43, 48, 45, 47, 46};
                ImGui::SetNextItemWidth(-1.f);
                ImGui::InputTextWithHint("##lineupName", "label (optional)", lineupNameBuf, sizeof(lineupNameBuf));
                ImGui::SetNextItemWidth(-1.f);
                ImGui::Combo("##lineupType", &lineupTypeIdx, kGrenadeTypes, IM_ARRAYSIZE(kGrenadeTypes));
                for (int t = 0; t < IM_ARRAYSIZE(kGrenadeTypes); ++t) {
                    if (t)
                        ImGui::SameLine();
                    ImGui::PushID(200 + t);
                    bool on = ((lineups::g_typeMask >> t) & 1u) != 0;
                    if (ImGui::Checkbox("##lt", &on))
                        lineups::g_typeMask =
                            on ? (lineups::g_typeMask | (1u << t)) : (lineups::g_typeMask & ~(1u << t));
                    ImGui::PopID();
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip("%s", kGrenadeTypes[t]);
                }
                if (arctic_ui::Button("Save position here", ImVec2(-1, arctic_ui::DropdownHeight()))) {
                    if (lineups::CaptureHere(kGrenadeIds[lineupTypeIdx], lineupNameBuf)) {
                        lineupNameBuf[0] = '\0';
                        profileSaved = false;
                    }
                }
                reveal("Grenade lineups");
                lineups::Load();
                {
                    const auto& saved = lineups::All();
                    int shown = 0;
                    for (int i = 0; i < int(saved.size()); ++i) {
                        const auto& entry = saved[i];
                        ImGui::PushID(i);
                        char row[96];
                        const char* kind = "nade";
                        switch (entry.grenade) {
                        case 44:
                            kind = "smoke";
                            break;
                        case 43:
                            kind = "flash";
                            break;
                        case 48:
                            kind = "he";
                            break;
                        case 45:
                            kind = "molotov";
                            break;
                        case 47:
                            kind = "incend";
                            break;
                        case 46:
                            kind = "decoy";
                            break;
                        }
                        std::snprintf(row, sizeof(row), "%s  %s", kind,
                                      entry.name.empty() ? "(unnamed)" : entry.name.c_str());
                        ImGui::TextUnformatted(row);
                        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 26.f * scale);
                        if (ImGui::SmallButton("x"))
                            lineups::Remove(i);
                        ImGui::PopID();
                        if (++shown >= 6)
                            break;
                    }
                    if (!saved.empty())
                        ImGui::TextDisabled("%d saved", int(saved.size()));
                    else
                        ImGui::TextDisabled("Stand at a spot and save it.");
                }
                endCard();
            } // ARCTIC-REMOVED-LINEUPS

                beginCard("##worldExtras", "Grenades & environment", 1, 1, 2);
                ImGui::BeginDisabled(!espEnabled);
                check("grenadePrediction", "Grenade prediction", espDetails[1], &espPalette.details[1]);
                if (espDetails[1]) {
                    const auto at = ImGui::GetCursorScreenPos();
                    const float width = ImGui::GetContentRegionAvail().x, height = arctic_ui::DropdownHeight();
                    if (arctic_ui::DropdownButton("trajectoryOptions", "Trajectory options", width, scale))
                        ImGui::OpenPopup("##trajectoryOptions");
                    openSearchedPopup("##trajectoryOptions", {"Trajectory options", "Path thickness", "Bounce markers",
                                                              "Endpoint marker", "Flight time", "Path glow"});
                    if (arctic_ui::BeginDropdownPopup("##trajectoryOptions", at, width, height, scale)) {
                        ImGui::TextUnformatted("Path thickness");
                        ImGui::SetNextItemWidth(-1);
                        if (arctic_ui::SliderFloat("##pathThickness", &grenadePathThickness, .5f, 4.f, scale))
                            profileSaved = false;
                        reveal("Path thickness");
                        check("bounceMarkers", "Bounce markers", grenadeBounceMarkers);
                        check("endpointMarker", "Endpoint marker", grenadeEndpoint);
                        check("flightTime", "Flight time", grenadeFlightTime);
                        check("pathGlow", "Path glow", grenadePathGlow);
                        arctic_ui::EndDropdownPopup();
                    }
                }
                if (matches("Max distance")) {
                    char distance[24];
                    std::snprintf(distance, sizeof(distance), "%.2f m", espRange);
                    if (arctic_ui::ScalarRow("##range", "rangeValue", "Max distance", distance, espRange, 1.f, 100.f,
                                             scale, ThemeText()))
                        profileSaved = false;
                    reveal("Max distance");
                }
                ImGui::EndDisabled();
                const bool skyboxOpen = arctic_ui::AccordionTrigger("##skyboxAccordion", ImGui::GetCursorScreenPos(),
                                                                    ImGui::GetContentRegionAvail().x * .45f,
                                                                    arctic_controls::Grid(arctic_controls::RowUnits()), scale);
                check("skybox", "Skybox", skyboxEnabled, nullptr, false, true, nullptr, true);
                arctic_ui::ExpandedOptions("##skyboxOptions", skyboxOpen, scale, [&] {
                    ImGui::BeginDisabled(!skyboxEnabled);
                    const char* skyTints[] = {"Blue", "Red", "Green", "Purple", "Orange", "Cyan", "Pink", "White"};
                    select("skyTint", "Sky colour", skyTints, 8, skyboxTintPreset, nullptr, false);
                    char skyValue[24];
                    std::snprintf(skyValue, sizeof(skyValue), "%.2f", skyboxTintStrength);
                    if (arctic_ui::ScalarRow("##skyStrength", "##skyStrength", "Tint strength", skyValue,
                                             skyboxTintStrength, 0.f, 8.f, scale, ThemeText()))
                        profileSaved = false;
                    ImGui::EndDisabled();
                });
                check("nightMode", "Night Mode", nightModeEnabled);
                if (nightModeEnabled) {
                    char value[24];
                    std::snprintf(value, sizeof(value), "%.2f", nightExposure);
                    if (arctic_ui::ScalarRow("##nightExposure", "##nightExposure", "Exposure", value, nightExposure,
                                             .05f, .8f, scale, ThemeText()))
                        profileSaved = false;
                }
                endCard();
            }
            // Inline right-hand preview extends the window; closing it restores
            // the original compact width without affecting either settings column.
            if (showPlayerPreview) {
                const bool previewVisible = beginCard("##playerPreview", "Preview", 2);
                if (previewVisible) {
                    const ImVec2 area = ImGui::GetContentRegionAvail();
                    if (area.x > 0.f && area.y > 0.f)
                        DrawVisualsCharacterPreview(ImGui::GetCursorScreenPos(), area);
                }
                endCard();
            }
            ImGui::PopFont();
            ImGui::PopStyleVar();
        } else if (activeTab == 5) {
                MenuStackProbe("tab-5");
            // World includes dropped items, eliminating the redundant Loot tab.
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
                                arctic_controls::BodySpacing(appearance::Density()));
            beginCard("##worldObjects", "World entities", 0, 0, 2);
            check("worldMaster", "ESP enabled", espEnabled, nullptr, true);
            ImGui::BeginDisabled(!espEnabled);
            check("hostages", "Hostages", espRight[2], &espPalette.world[2]);
            check("worldOther", "Other entities", espRight[3], &espPalette.world[3]);
            ImGui::EndDisabled();
            endCard();
            beginCard("##worldLoot", "Dropped items", 0, 1, 2);
            ImGui::BeginDisabled(!espEnabled);
            const char* worldModes[] = {"Off", "Text", "Icons"};
            select("droppedWeapons", "Dropped weapons", worldModes, 3, droppedWeaponLabelMode, &espPalette.world[0]);
            espRight[0] = droppedWeaponLabelMode != 0;
            select("droppedBomb", "Dropped bomb", worldModes, 3, droppedBombLabelMode, &espPalette.details[3]);
            espDetails[3] = droppedBombLabelMode != 0;
            ImGui::EndDisabled();
            endCard();
            beginCard("##worldPreview", "Preview", 1, 0, 2);
            const ImVec2 previewPos = ImGui::GetCursorScreenPos();
            const ImVec2 previewSize = ImGui::GetContentRegionAvail();
            if (previewSize.x > 0.f && previewSize.y > 0.f) {
                ImGui::Dummy(previewSize);
                DrawEspPreview(previewPos, previewSize);
            }
            endCard();
            ImGui::PopStyleVar();
        } else if (activeTab == 3) {
                MenuStackProbe("tab-3");
            beginCard("##miscFeatures", "Combat feedback", 0, 0, 2);
            ImGui::PushID(4);
            check("feature", miscFeatureLabels[4], miscFeatures[4]);
            ImGui::PopID();
            if (matches("Hit sound options")) {
                static double nextSoundRefresh = 0;
                const ImVec2 at = ImGui::GetCursorScreenPos();
                const float width = ImGui::GetContentRegionAvail().x, height = arctic_ui::DropdownHeight();
                const char* label = miscHitSoundFile.empty() ? "Default hit sound" : miscHitSoundFile.c_str();
                if (arctic_ui::DropdownButton("hitSoundPicker", label, width, scale)) {
                    nextSoundRefresh = 0;
                    ImGui::OpenPopup("##hitSoundOptions");
                }
                openSearchedPopup("##hitSoundOptions", {"Hit sound options"});
                if (arctic_ui::BeginDropdownPopup("##hitSoundOptions", at, width, height, scale)) {
                    // ListFiles only reads the cache; Refresh is what scans the folder.
                    const double now = ImGui::GetTime();
                    if (now >= nextSoundRefresh) {
                        hit_sounds::Refresh();
                        nextSoundRefresh = now + .5;
                    }
                    const auto sounds = hit_sounds::ListFiles();
                    auto chooseSound = [&](const char* title, const std::string& file, bool playable) {
                        ImGui::PushID(file.empty() ? "##defaultSound" : file.c_str());
                        // A .wav that is not PCM still lists, so it is visible
                        // instead of looking like a missing file.
                        ImGui::BeginDisabled(!playable);
                        ImGui::PushStyleVar(ImGuiStyleVar_SelectableRounding, appearance::Round(7.f) * scale);
#ifdef _WIN32
                        const float rowHeight = ImGui::GetFrameHeight();
                        const float iconWidth = 24.f * scale;
                        const float labelWidth = std::max(1.f, ImGui::GetContentRegionAvail().x - iconWidth -
                                                                   ImGui::GetStyle().ItemSpacing.x);
                        if (ImGui::Selectable(title, miscHitSoundFile == file, 0, ImVec2(labelWidth, rowHeight))) {
                            miscHitSoundFile = file;
                            profileSaved = false;
                        }
                        ImGui::SameLine();
                        if (ImGui::InvisibleButton("Preview sound", ImVec2(iconWidth, rowHeight),
                                                   ImGuiButtonFlags_EnableNav))
                            misc_runtime::PlayHitSound(file, miscHitSoundVolume);
                        const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
                        const ImVec2 center((min.x + max.x) * .5f, (min.y + max.y) * .5f);
                        const ImU32 colour =
                            ImGui::GetColorU32(ImGui::IsItemHovered() ? ImGuiCol_Text : ImGuiCol_TextDisabled);
                        auto point = [&](float x, float y) {
                            return ImVec2(center.x + x * scale, center.y + y * scale);
                        };
                        ImDrawList* draw = ImGui::GetWindowDrawList();
                        draw->AddRectFilled(point(-7, -2), point(-4, 2), colour);
                        draw->AddTriangleFilled(point(-5, 0), point(0, -5), point(0, 5), colour);
                        for (float radius : {4.f, 7.f}) {
                            draw->PathArcTo(point(-1, 0), radius * scale, -.65f, .65f, 8);
                            draw->PathStroke(colour, 0, std::max(1.f, scale));
                        }
#else
                        if (ImGui::Selectable(title, miscHitSoundFile == file)) {
                            miscHitSoundFile = file;
                            profileSaved = false;
                        }
#endif
                        ImGui::PopStyleVar();
                        ImGui::EndDisabled();
                        ImGui::PopID();
                    };
                    chooseSound("Default hit sound", {}, true);
                    if (sounds.empty())
                        ImGui::TextDisabled("%s", hit_sounds::Status().c_str());
                    else {
                        const float listHeight = std::min<size_t>(sounds.size(), 6) *
                                                 (ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y);
                        if (ImGui::BeginChild("##soundFiles", ImVec2(0, listHeight), ImGuiChildFlags_None,
                                              ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
                            arctic_ui::SmoothChildScroll(scale);
                            for (const auto& file : sounds)
                                chooseSound(file.first.c_str(), file.first, file.second);
                        }
                        arctic_ui::ScrollEndShadow(scale);
                        ImGui::EndChild();
                        ImGui::TextDisabled("%s", hit_sounds::Status().c_str());
                    }
                    arctic_ui::EndDropdownPopup();
                }
                char volume[24];
                std::snprintf(volume, sizeof(volume), "%.0f%%", miscHitSoundVolume);
                if (arctic_ui::ScalarRow("##hitSoundVolume", "##hitSoundVolume", "Hit sound volume", volume,
                                         miscHitSoundVolume, 0.f, 100.f, scale, ThemeText()))
                    profileSaved = false;
                reveal("Hit sound options");
            }
            if (matches("Log Events")) {
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted("Log Events");
                ImGui::SameLine();
                const float width = std::min(arctic_controls::Grid(ui::CTRL_W), ImGui::GetContentRegionAvail().x);
                const float height = arctic_ui::DropdownHeight();
                ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - width);
                const ImVec2 at = ImGui::GetCursorScreenPos();
                int count = 0;
                for (bool enabled : miscLogEvents)
                    count += int(enabled);
                const std::string summary = count ? std::to_string(count) + " selected" : "Off";
                if (arctic_ui::DropdownButton("##logEvents", summary.c_str(), width, scale))
                    ImGui::OpenPopup("##eventOptions");
                openSearchedPopup("##eventOptions",
                                  {"Log Events", "Hits", "Misses", "Damage", "Purchases", "Round Events"});
                if (arctic_ui::BeginDropdownPopup("##eventOptions", at, std::max(width, 210 * scale), height, scale)) {
                    for (int i = 0; i < 5; ++i) {
                        ImGui::PushID(i);
                        check("event", miscLogLabels[i], miscLogEvents[i]);
                        ImGui::PopID();
                    }
                    arctic_ui::EndDropdownPopup();
                }
                reveal("Log Events");
            }
            endCard();
            beginCard("##miscMatch", "Match utilities", 0, 1, 2);
            check("spectators", "Spectator list", espDetails[4], &espPalette.details[4]);
            ImGui::PushID(2);
            check("feature", miscFeatureLabels[2], miscFeatures[2]);
            ImGui::PopID();
            ImGui::PushID(7);
            check("feature", miscFeatureLabels[7], miscFeatures[7]);
#ifdef _WIN32
            auto_accept::Configure(miscFeatures[7]); // ARCTIC-ACCEPT
#endif
            
            
            ImGui::PopID();
#ifdef _WIN32
            if (miscFeatures[7])
                ImGui::TextWrapped("%s", auto_accept::Status());
            if (miscPreserveKillfeed)
                ImGui::TextWrapped("%s", native_utilities::killfeedStatus.load());
            if (miscDynamicLight)
                ImGui::TextWrapped("%s", native_utilities::lightStatus.load());
#endif
            endCard();
            beginCard("##miscMovement", "Movement", 1, 0, 3);
            check("untrustedMode", "Untrusted Mode", miscUntrustedMode);
            ImGui::BeginDisabled(!miscUntrustedMode);
            check("bunnyHop", "Bunny Hop", miscMovement[0]);
            check("airStrafe", "Air Strafe", miscMovement[1]);
            static bool miscSlowWalk = false;
            check("slowWalk", "Slow walk", miscSlowWalk);
#ifdef _WIN32
            bunny_hop::SetSlowWalk(miscSlowWalk, 0.40f);
#endif
            ImGui::EndDisabled();
            endCard();
            beginCard("##miscHud", "HUD", 1, 1, 2);
// bound to menu state so the overlay can read it.
            check("customHud", "Enable custom HUD", customHud, nullptr, false, false);
            check("speedCounter", "Speed counter", miscSpeedCounter);
            check("speedHistory", "Speed history", miscSpeedGraph);
            check("preserveKillfeed", "Preserve killfeed", miscPreserveKillfeed);
            check("weaponScoreboard", "Weapon scoreboard", miscWeaponScoreboard);
            check("showWatermark", "Show watermark", miscShowWatermark);
            ImGui::BeginDisabled(!miscShowWatermark);
            check("showFps", "FPS on watermark", miscShowFps);
            check("showClock", "Clock on watermark", miscShowClock);
            ImGui::EndDisabled();
            endCard();
        } else {
            ImGui::SetCursorScreenPos(p(contentLeft,panelTop));
            arctic_settings::RenderFeatureLibrary(scale,settingsWidth*scale,
                                                  std::max(1.f,(contentBottom-panelTop)*scale));
        }
        if (!draggedPanel.empty() && dragTab == pageKey) {
            const auto mouse = ImGui::GetIO().MousePos;
            const auto start = p(contentLeft, panelTop);
            const auto end = p(contentLeft + settingsWidth, contentBottom);
            const bool inside = mouse.x >= start.x && mouse.x <= end.x && mouse.y >= start.y && mouse.y <= end.y;
            // Show a gentle theme-coloured pulse on movable card headers only
            // while a drag is active. Draw above the child windows, not behind them.
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                const float pulse = .5f + .5f * std::sin(static_cast<float>(ImGui::GetTime() * 6.283185307 / 1.2));
                const ImVec4 accent = arctic_theme::Accent();
                auto* feedback = ImGui::GetForegroundDrawList();
                feedback->PushClipRect(start, end, true);
                for (const auto& panel : panelBounds) {
                    const bool moving = draggedPanel == panel.id;
                    const float opacity = (moving ? .42f : .18f) + (moving ? .50f : .42f) * pulse;
                    const float inset = 8.f * scale;
                    const float y = panel.top + 3.f * scale;
                    if (panel.right - panel.left <= 2.f * inset)
                        continue;
                    feedback->AddRectFilled(
                        {panel.left + inset, y}, {panel.right - inset, y + 2.5f * scale},
                        ImGui::ColorConvertFloat4ToU32({accent.x, accent.y, accent.z, accent.w * opacity}),
                        1.25f * scale);
                }
                feedback->PopClipRect();
            }
            if (inside && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
                PanelColumns next = layout;
                int sourceColumn = -1;
                std::size_t sourceRow = 0;
                for (int c = 0; c < 2; ++c) {
                    const auto found = std::find(next[c].begin(), next[c].end(), draggedPanel);
                    if (found != next[c].end()) {
                        sourceColumn = c;
                        sourceRow = static_cast<std::size_t>(found - next[c].begin());
                        break;
                    }
                }
                if (sourceColumn >= 0 && validPanels.size() == 2) {
                    // Snap to the nearest edge of the other card. Its displayed
                    // bounds also work when the two cards already fill one column.
                    const auto other = std::find_if(panelBounds.begin(), panelBounds.end(),
                                                    [&](const auto& panel) { return draggedPanel != panel.id; });
                    if (other != panelBounds.end()) {
                        const float dx = (mouse.x - (other->left + other->right) * .5f) /
                                         std::max(1.f, (other->right - other->left) * .5f);
                        const float dy = (mouse.y - (other->top + other->bottom) * .5f) /
                                         std::max(1.f, (other->bottom - other->top) * .5f);
                        next[0].clear();
                        next[1].clear();
                        if (std::abs(dx) > std::abs(dy)) {
                            const int target = dx < 0.f ? 0 : 1;
                            next[target].push_back(draggedPanel);
                            next[1 - target].push_back(other->id);
                        } else {
                            if (dy < 0.f)
                                next[0] = {draggedPanel, other->id};
                            else
                                next[0] = {other->id, draggedPanel};
                        }
                    }
                } else if (sourceColumn >= 0) {
                    const int targetColumn = mouse.x < (start.x + end.x) * .5f ? 0 : 1;
                    auto& source = next[sourceColumn];
                    auto& destination = next[targetColumn];
                    // A full destination column swaps its nearest card instead
                    // of producing a third row and an unbalanced grid.
                    if (targetColumn != sourceColumn && destination.size() >= 2 && validPanels.size() <= 4) {
                        std::size_t nearest = 0;
                        float distance = FLT_MAX;
                        for (std::size_t i = 0; i < destination.size(); ++i) {
                            const auto bounds =
                                std::find_if(panelBounds.begin(), panelBounds.end(),
                                             [&](const auto& panel) { return destination[i] == panel.id; });
                            if (bounds == panelBounds.end())
                                continue;
                            const float delta = std::abs(mouse.y - (bounds->top + bounds->bottom) * .5f);
                            if (delta < distance) {
                                distance = delta;
                                nearest = i;
                            }
                        }
                        std::swap(source[sourceRow], destination[nearest]);
                    } else {
                        source.erase(source.begin() + sourceRow);
                        std::size_t insertAt = 0;
                        for (const auto& name : destination) {
                            const auto bounds = std::find_if(panelBounds.begin(), panelBounds.end(),
                                                             [&](const auto& panel) { return name == panel.id; });
                            if (bounds != panelBounds.end() && mouse.y >= (bounds->top + bounds->bottom) * .5f)
                                ++insertAt;
                        }
                        destination.insert(destination.begin() + insertAt, draggedPanel);
                    }
                }
                if (next != layout) {
                    layout = std::move(next);
                    profileSaved = false;
                }
            }
            if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
                draggedPanel.clear();
        }
        if (!colourPickerDrawn)
            drawLiveColourPicker();
        ImGui::PopStyleVar(); // Page fade.
        ImGui::PopStyleVar(6);
        ImGui::PopFont();
    }
    MenuStackProbe("pre-end");
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleVar(); // Menu scrollbar size.
}
} // namespace base_ui
