#pragma once
#include "imgui.h"
#include <string>

namespace arctic_menu {
    // Five pages in the same order as the sidebar and icon switch.
    inline int activeTab = 0;
    inline int activeProfile = 0;
    inline bool profileSaved = false;
    inline std::string menuTitle = "CS2";
    inline std::string menuSubtitle = "EXTERNAL";
    inline ImFont* gTitleFont = nullptr;

    // Tab IDs 0..4 are stable; World is ID 5 but appears immediately below Visuals.
    inline const char* tabs[6] = { "Aimbot", "Visuals", "Skin Changer", "Misc", "Settings", "World" };

    // Boolean flags
    inline bool espEnabled = false;
    inline bool espLeft[4] = { false, false, false, false };
    inline bool espRight[4] = { false, false, false, false };
    inline bool espExtras[5] = { false, false, false, false, false };
    inline bool espDetails[5] = { false, false, false, false, false };
    inline float espRange = 50.f;
    inline int espBoxStyle=0,espBarStyle=0,espSnapStyle=0;
    inline bool espBarValues=false;
    // Visual environment effect, disabled by default. Lower exposure is darker.
    inline bool nightModeEnabled = false;
    inline float nightExposure = 0.18f;
    inline bool particleChams=false;
    inline int particleStyle=0;
    inline float particleRadius=9.f,particleSpeed=.4f;
    inline ImVec4 particleColour{.31f,.7f,1.f,.9f};
    inline int chamsAnimation=0;
    inline float chamsAnimationSpeed=1.f;
    inline int chamsMode = 0; // Stable IDs 0–3: Off, Flat, Shaded, Glow; imported presets use 4–12.
    inline int weaponLabelMode = 0; // 0 = Off, 1 = Text, 2 = Icons.
    inline bool chamsInView = false;
    inline bool chamsBehindWalls = false;
    inline ImVec4 chamsVisibleGlow=ImVec4(.25f,.85f,1.f,1.f),chamsHiddenGlow=ImVec4(.25f,.85f,1.f,1.f);
    inline ImVec4 chamsVisible = ImVec4(.22f, .65f, 1.f, 1.f);
    inline ImVec4 chamsOccluded = ImVec4(.75f, .32f, 1.f, 1.f);
    // Persistent controls consumed by the guarded basic aiming runtime.
    struct AimSettings {
        bool enabled = false;
        ImGuiKey key = ImGuiKey_MouseRight;
        int mode = 0, bone = 0;
        float smoothness = 5.f, fov = 120.f;
        int reactionDelay = 0;
        bool players = false, enemiesOnly = false, team = false;
        bool visibilityCheck = false, smokeCheck = false, flashCheck = false;
        bool recoilControl = false, silentAim = false, autoStop = false;
        bool targetLock = false;
    };
    struct TriggerSettings {
        bool enabled=false, headOnly=false;
        ImGuiKey key=ImGuiKey_MouseX2;
        int mode=0;
        float delay=100.f, hitchance=50.f;
    };
    inline TriggerSettings triggerSettings;
    inline AimSettings aimSettings;
    inline bool capturingTriggerKey=false;
    inline int triggerCaptureFrame=0;
    inline bool capturingAimKey = false;
    inline int aimCaptureFrame = 0;

    inline const char* AimKeyName(ImGuiKey key) {
        switch(key) {
        case ImGuiKey_MouseLeft: return "Mouse 1";
        case ImGuiKey_MouseRight: return "Mouse 2";
        case ImGuiKey_MouseMiddle: return "Mouse 3";
        case ImGuiKey_MouseX1: return "Mouse 4";
        case ImGuiKey_MouseX2: return "Mouse 5";
        default: return ImGui::GetKeyName(key);
        }
    }

    inline const char* miscMovementLabels[]={"Bunny Hop","Air Strafe","Jump Bug","No Fall Damage",
        "Standalone Quick Stop","Strafe Assist","Edge Jump","Slow Walk","Fast Ladder"};

    inline const char* miscFeatureLabels[]={"Quick Switch","","Prevent AFK Kick","Unlock Loadout","Hit Sound",
        "Automatic Purchase","Automatic Grenade Release","Auto-Accept Matchmaking"};
    inline const char* miscLogLabels[]={"Hits","Misses","Damage","Purchases","Round Events"};
    
    inline bool miscMovement[9]{},miscFeatures[8]{},miscLogEvents[5]{};
    inline bool miscUntrustedMode = false;
    inline bool settingsLeft[4] = { true, false, false, false };
    inline bool settingsRight[4] = { false, false, false, false };



    // Color palette for ESP and Chams.
    struct EspPalette {
        ImVec4 box = ImVec4(1.f, .19f, .39f, 1.f);
        ImVec4 name = ImVec4(.95f, .97f, 1.f, 1.f);
        ImVec4 health = ImVec4(.25f, .96f, .53f, 1.f);
        ImVec4 box3d = ImVec4(.65f, .42f, 1.f, 1.f);
        ImVec4 skeleton = ImVec4(.4f, .8f, 1.f, 1.f);
        ImVec4 distance = ImVec4(.65f, .85f, 1.f, 1.f);
        ImVec4 team = ImVec4(.1f, .7f, 1.f, 1.f);
        ImVec4 snap = ImVec4(1.f, .8f, .25f, 1.f);
        ImVec4 weapon = ImVec4(.3f, 1.f, .55f, 1.f);
        ImVec4 world[4] = { ImVec4(.3f,1.f,.55f,1.f),ImVec4(.8f,.3f,1.f,1.f),ImVec4(.95f,.45f,.85f,1.f),ImVec4(1.f,.85f,.25f,1.f) };
        ImVec4 details[5] = { ImVec4(1.f,.25f,.45f,1.f),ImVec4(1.f,.94f,.35f,1.f),ImVec4(.3f,1.f,.65f,1.f),ImVec4(1.f,.7f,.2f,1.f),ImVec4(.65f,.7f,1.f,1.f) };
    };

    inline EspPalette espPalette;
    inline bool espBoxFill=false;
    inline bool espPlayerStatus=false, espArmorBar=false;
    inline ImVec4 espArmorColour{0.2f,0.55f,1.f,1.f}; inline ImVec4 espPlayerStatusColour{1,1,1,1};
    inline bool miscShowFps=false;
    inline ImVec4 espBoxFillColour{0,0,0,0.5f};

}
