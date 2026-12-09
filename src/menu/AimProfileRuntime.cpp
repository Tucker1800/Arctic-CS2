#include "src/menu/Base_Menu.h"
#include "src/menu/Menu_State.hpp"
#include "src/rage/RageSettings.hpp"

namespace base_ui {
    using namespace arctic_menu;
    void SetAimWeaponCategory(const char* weapon) {activeAimCategory=aim_profiles::Resolve(weapon?weapon:"");}
    bool HasAimConfigurations() {return aimProfiles.AnyEnabled();}
    int AimConfigurationSource() {
        const int i=int(activeAimCategory);
        return aimProfiles.globalOverride && i>=0 && i<6 && aimProfiles.categories[i].enabled?i+1:0;
    }

    LiveAimSettings GetLiveAimSettings() {
        const auto& a = aimProfiles.Effective(activeAimCategory).aim;
        LiveAimSettings out{ a.enabled,a.key,a.mode,a.hitboxes,a.smoothness,a.fov,a.reactionDelay,
            a.players,a.enemiesOnly,a.team,
            a.recoilControl,a.targetLock,a.humanisation,a.recoilX,a.recoilY,a.recoilVisual,ImGui::ColorConvertFloat4ToU32(a.recoilVisualColour),
            a.overshoot,a.whiff,a.tremor,a.settle,a.deadzone,a.pitchLooseness,a.maxTurnSpeed,a.reactionJitter,
            a.hitboxPriority,a.targetSwitchMargin,a.showFovCircle,a.leadScale,a.latency };
        if (rage::settings.enabled) { out.enabled = false; out.recoilControl = false; out.recoilVisual = false; }
        return out;
    }

    LiveTriggerSettings GetLiveTriggerSettings() {
        const auto& t=aimProfiles.Effective(activeAimCategory).trigger;
        LiveTriggerSettings out{t.enabled,t.key,t.mode,t.delay,t.headOnly,t.hitchance,
            t.humanised,t.humanReaction,t.humanWhiff*.01f,
            t.wallbang,t.wallThickness};
        if (rage::settings.enabled) out.enabled = false;
        return out;
    }

sound_esp::Settings GetLiveSoundSettings() {
    const auto& snd = aimProfiles.Effective(activeAimCategory).sound;
    sound_esp::Settings out;
    out.enabled = snd.enabled;
    out.enemies = snd.enemies;
    out.friendly = snd.friendly;
    out.teammatesEnemies = snd.teammatesEnemies;
    out.enemyColour = ImGui::ColorConvertFloat4ToU32(snd.enemyColour);
    out.friendlyColour = ImGui::ColorConvertFloat4ToU32(snd.friendlyColour);
    out.maxDistance = snd.maxDistance;
    out.dimOccluded = snd.dimOccluded;
    return out;
}
}
