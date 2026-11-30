#include "src/menu/Base_Menu.h"
#include "src/menu/Menu_State.hpp"

namespace base_ui {
    using namespace arctic_menu;
    void SetAimWeaponCategory(const char* weapon) {activeAimCategory=aim_profiles::Resolve(weapon?weapon:"");}
    bool HasAimConfigurations() {return aimProfiles.AnyEnabled();}
    int AimConfigurationSource() {
        const int i=int(activeAimCategory);
        return i>=0 && i<6 && aimProfiles.categories[i].enabled?i+1:0;
    }

    LiveAimSettings GetLiveAimSettings() {
        const auto& a = aimProfiles.Effective(activeAimCategory).aim;
        return { a.enabled,a.key,a.mode,a.hitboxes,a.smoothness,a.fov,a.reactionDelay,
            a.players,a.enemiesOnly,a.team,
            a.recoilControl,a.targetLock,a.humanisation,a.recoilX,a.recoilY,a.recoilVisual,ImGui::ColorConvertFloat4ToU32(a.recoilVisualColour),
            a.overshoot,a.whiff,a.tremor,a.settle,a.deadzone,a.pitchLooseness,a.maxTurnSpeed,a.reactionJitter,
            a.hitboxPriority,a.targetSwitchMargin,a.showFovCircle,a.leadScale,a.latency };
    }

    LiveTriggerSettings GetLiveTriggerSettings() {
        const auto& t=aimProfiles.Effective(activeAimCategory).trigger;
        return {t.enabled,t.key,t.mode,t.delay,t.headOnly,t.hitchance};
    }

}
