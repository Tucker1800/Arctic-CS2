#pragma once
#include "imgui.h"
#include <array>
#include <string_view>

namespace aim_profiles {
    struct AimSettings {
        bool enabled = false;
        ImGuiKey key = ImGuiKey_MouseRight;
        int mode = 0, hitboxes = 1, hitboxPriority = 0; // Nearest, Head first, Body first.
        float smoothness = 5.f, fov = 120.f, targetSwitchMargin = 1.5f;
        int reactionDelay = 0;
        bool players = false, enemiesOnly = false, team = false;
        bool recoilVisual = false;
        bool showFovCircle = false;
        ImVec4 recoilVisualColour{1.f,202.f/255.f,90.f/255.f,1.f};
        bool recoilControl = false;
        bool targetLock = false;
        float humanisation = 55.f, recoilX = 100.f, recoilY = 100.f;
        // Humanisation feel. Percent units are converted in ToHumanParams().
        float overshoot = 22.f;        // % of angular error travelled past the target
        float whiff = 8.f;             // % chance of landing short on the first flick
        float leadScale = 75.f;        // % of true lead applied to moving targets
        float latency = 18.f;          // ms of shot/network latency fed into the lead
        float tremor = 0.30f;          // degrees of idle hand shake
        float settle = 55.f;           // % corrective damping after a flick
        float deadzone = 15.f;         // hundredths of a degree
        float pitchLooseness = 18.f;   // % vertical lag
        float maxTurnSpeed = 900.f;    // deg/sec ceiling
        float reactionJitter = 50.f;   // % spread on the reaction delay
    };
    struct TriggerSettings {
        bool enabled=false, headOnly=false;
        ImGuiKey key=ImGuiKey_MouseX2;
        int mode=0;
        float delay=100.f, hitchance=50.f;
        bool humanised=false;
        float humanReaction=120.f, humanWhiff=6.f;
        bool wallbang=false;
        float wallThickness=25.f;
    };

    struct SoundSettings {
        bool enabled=false, enemies=false, friendly=false, teammatesEnemies=false, dimOccluded=false;
        float maxDistance=1800.f;
        ImVec4 enemyColour{1.f,55/255.f,55/255.f,100/255.f};
        ImVec4 friendlyColour{55/255.f,155/255.f,1.f,100/255.f};
    };
    enum class Category { Unknown=-1,Pistols,SMGs,Rifles,Snipers,Shotguns,MachineGuns };
    inline constexpr const char* Labels[]={"Pistols","SMGs","Rifles","Snipers","Shotguns","Machine Guns"};
    inline constexpr const char* Keys[]={"pistols","smgs","rifles","snipers","shotguns","machineGuns"};
    struct Profile {AimSettings aim;TriggerSettings trigger;SoundSettings sound;};
    struct Override {bool enabled=false,initialized=false;Profile settings;};
    struct Store {
        Profile global;
        bool globalOverride=false;
        std::array<Override,6> categories;
        const Profile& Effective(Category category) const {
            const int i=int(category);
            return globalOverride && i>=0 && i<6 && categories[i].enabled?categories[i].settings:global;
        }
        bool AnyEnabled() const {
            if(global.aim.enabled || global.trigger.enabled || global.aim.recoilVisual)return true;
            if(globalOverride) for(const auto& entry:categories)if(entry.enabled && (entry.settings.aim.enabled || entry.settings.trigger.enabled || entry.settings.aim.recoilVisual))return true;
            return false;
        }
        void Enable(int i,bool enabled) {
            if(i<0 || i>=6)return;
            auto& entry=categories[i];
            if(enabled && !entry.initialized) {entry.settings=global;entry.initialized=true;}
            entry.enabled=enabled;
        }
        void Reset(int i) {if(i>=0 && i<6)categories[i]=Override{};}
    };
    // Stable designer IDs and category membership from catalogue/weapons.tsv.
    inline Category Resolve(std::string_view weapon) {
        struct Entry {std::string_view weapon;Category category;};
        static constexpr Entry entries[]={
            {"weapon_cz75a",Category::Pistols},
            {"weapon_deagle",Category::Pistols},
            {"weapon_elite",Category::Pistols},
            {"weapon_fiveseven",Category::Pistols},
            {"weapon_glock",Category::Pistols},
            {"weapon_hkp2000",Category::Pistols},
            {"weapon_p250",Category::Pistols},
            {"weapon_revolver",Category::Pistols},
            {"weapon_tec9",Category::Pistols},
            {"weapon_usp_silencer",Category::Pistols},
            {"weapon_ak47",Category::Rifles},
            {"weapon_aug",Category::Rifles},
            {"weapon_awp",Category::Snipers},
            {"weapon_famas",Category::Rifles},
            {"weapon_g3sg1",Category::Snipers},
            {"weapon_galilar",Category::Rifles},
            {"weapon_m4a1_silencer",Category::Rifles},
            {"weapon_m4a1",Category::Rifles},
            {"weapon_scar20",Category::Snipers},
            {"weapon_sg556",Category::Rifles},
            {"weapon_ssg08",Category::Snipers},
            {"weapon_mac10",Category::SMGs},
            {"weapon_mp5sd",Category::SMGs},
            {"weapon_mp7",Category::SMGs},
            {"weapon_mp9",Category::SMGs},
            {"weapon_p90",Category::SMGs},
            {"weapon_bizon",Category::SMGs},
            {"weapon_ump45",Category::SMGs},
            {"weapon_m249",Category::MachineGuns},
            {"weapon_mag7",Category::Shotguns},
            {"weapon_negev",Category::MachineGuns},
            {"weapon_nova",Category::Shotguns},
            {"weapon_sawedoff",Category::Shotguns},
            {"weapon_xm1014",Category::Shotguns},
        };
        for(const auto& entry:entries)if(entry.weapon==weapon)return entry.category;
        return Category::Unknown;
    }
}
