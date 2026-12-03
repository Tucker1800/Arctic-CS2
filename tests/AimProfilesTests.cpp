#include <windows.h>
#include "src/aim/AimProfilesJson.hpp"
#include "src/menu/Menu_State.hpp"
#include "src/settings/Settings.hpp"
#include "src/menu/Base_Menu.h"
#include <cstdio>
#include <stdexcept>
void Check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
int main() {
    using namespace aim_profiles;
    using namespace arctic_menu;
    try {
        Check(!base_ui::HasAimConfigurations(),"All default aim/trigger profiles disabled");
        const auto defaults=arctic_settings::CaptureConfig();
        for(auto it=defaults.at("settings").begin();it!=defaults.at("settings").end();++it)
            if(it.value().is_boolean() && it.key()!="settingsLeft.0")Check(!it.value().get<bool>(),"Default feature toggles must be off");
        Store store;store.globalOverride=true;
        store.global.aim.fov=17;store.global.trigger.delay=43;
        Check(store.Effective(Category::Rifles).aim.fov==17,"Initial inheritance");
        store.Enable(2,true);
        Check(store.categories[2].settings.trigger.delay==43,"First enable copies trigger settings");
        store.categories[2].settings.aim.fov=9;store.global.aim.fov=24;
        Check(store.Effective(Category::Rifles).aim.fov==9,"Override independent from Global");
        Check(store.Effective(Category::Pistols).aim.fov==24,"Live Global inheritance");
        store.Enable(3,true);store.categories[3].settings.aim.fov=3;
        Check(store.Effective(Category::Rifles).aim.fov==9,"Categories independent");
        store.Enable(2,false);
        Check(store.Effective(Category::Rifles).aim.fov==24,"Disable returns to Global");
        store.Enable(2,true);
        Check(store.categories[2].settings.aim.fov==9,"Re-enable preserves saved override");
        store.Reset(3);Check(!store.categories[3].enabled,"Reset removes override");
        store.Enable(3,true);Check(store.categories[3].settings.aim.fov==24,"Enable after reset copies current Global");
        Check(store.Effective(Category::Unknown).aim.fov==24,"Unknown uses Global");
        const char* examples[]={"weapon_glock","weapon_mp9","weapon_ak47","weapon_awp","weapon_nova","weapon_negev"};
        for(int i=0;i<6;++i)Check(int(Resolve(examples[i]))==i,"All category resolutions");
        Check(Resolve("weapon_knife")==Category::Unknown && Resolve("weapon_hegrenade")==Category::Unknown,"Non-firearm fallback");
        Check(Resolve("weapon_ssg08")==Category::Snipers && Resolve("weapon_mag7")==Category::Shotguns,"Broad catalogue groups split correctly");
        // Locked targets must win when a challenger is within the switching
        // threshold regardless of the order in which candidates are scanned.
        aim_core::Selection lockedFirst(10.f,42,1.5f);
        Check(lockedFirst.Consider(42,3.f),"Can select existing target first");
        Check(!lockedFirst.Consider(7,2.f) && lockedFirst.chosen==42,
            "Similar challenger does not displace locked target");
        aim_core::Selection lockedLast(10.f,42,1.5f);
        Check(lockedLast.Consider(7,2.f),"Initial challenger temporarily selected");
        Check(lockedLast.Consider(42,3.f) && lockedLast.chosen==42,
            "Locked target wins even when encountered later");
        aim_core::Selection clearlyBetter(10.f,42,1.5f);
        clearlyBetter.Consider(42,3.f);
        Check(clearlyBetter.Consider(7,.5f) && clearlyBetter.chosen==7,
            "Challenger outside switching threshold may displace lock");
        store.Enable(4,true);store.categories[4].settings.aim.fov=7;store.Enable(4,false);
        aimProfiles=store;
        base_ui::SetAimWeaponCategory("weapon_ak47");
        Check(base_ui::GetLiveAimSettings().fov==9,"Runtime getter uses equipped rifle override");
        base_ui::SetAimWeaponCategory("weapon_glock");
        Check(base_ui::GetLiveAimSettings().fov==24,"Runtime getter follows weapon switch to inherited pistols");
        aimProfiles.categories[2].settings.trigger.enabled=true;
        base_ui::SetAimWeaponCategory("weapon_ak47");
        Check(base_ui::GetLiveTriggerSettings().enabled,"Runtime trigger getter uses same category");
        base_ui::SetAimWeaponCategory("weapon_knife");
        Check(!base_ui::GetLiveTriggerSettings().enabled,"Runtime unknown returns Global trigger");
        aimSettings.overshoot=31;aimSettings.recoilVisualColour.x=.25f;
        aimSettings.hitboxPriority=1;aimSettings.targetSwitchMargin=2.5f;aimSettings.showFovCircle=true;
        aimProfiles.categories[2].settings.aim.hitboxPriority=2;
        espSnapOrigin=2;espBoxThickness=2.5f;
        espHealthBoxColour=espBoxGlow=espSkeletonJoints=true;
        espBoxGlowStrength=.65f;
        espOffscreenArrows=espOffscreenDistance=true;espOffscreenArrowSize=18.f;
        espPalette.offscreen.x=.2f;
        miscCrosshair=2;miscCrosshairSize=8.f;miscCrosshairThickness=2.f;miscShowClock=true;
        auto saved=arctic_settings::CaptureConfig();
        const auto disk=std::filesystem::temp_directory_path()/("ArcticAimProfiles-"+std::to_string(GetCurrentProcessId())+".json");
        Check(arctic_settings::WriteConfigFile(disk,saved),"Settings file write");
        aimProfiles=Store{};
        Check(arctic_settings::ReadConfigFile(disk),"Settings file read");
        Check(arctic_settings::CaptureConfig()==saved,"Actual settings file round trip");
        std::filesystem::remove(disk);
        aimProfiles=Store{};
        Check(arctic_settings::ApplyConfig(saved),arctic_settings::configStatus.c_str());
        Check(aimProfiles.categories[2].enabled && aimProfiles.categories[2].settings.aim.fov==9,"Category save/load");
        Check(aimProfiles.categories[2].settings.aim.hitboxPriority==2,"Category hitbox preference persists");
        Check(aimSettings.overshoot==31 && aimSettings.recoilVisualColour.x==.25f,"All movement and colour settings persist");
        Check(aimSettings.hitboxPriority==1 && aimSettings.targetSwitchMargin==2.5f &&
            aimSettings.showFovCircle,"New aim settings round trip");
        Check(espSnapOrigin==2 && espBoxThickness==2.5f && miscCrosshair==2 &&
            miscCrosshairSize==8.f && miscCrosshairThickness==2.f && miscShowClock,
            "Visual and Misc controls round trip");
        Check(espHealthBoxColour && espBoxGlow && espSkeletonJoints &&
            espBoxGlowStrength==.65f && espOffscreenArrows && espOffscreenDistance &&
            espOffscreenArrowSize==18.f && espPalette.offscreen.x==.2f,
            "Visual effect controls and colours persist");
        aimProfiles.Enable(4,true);
        Check(aimProfiles.categories[4].settings.aim.fov==7,"Disabled override survives save/load for re-enable");
        const auto before=arctic_settings::CaptureConfig();
        auto invalid=before;invalid["aimCategories"]["rifles"]["settings"]["aim.fov"]=999;
        Check(!arctic_settings::ApplyConfig(invalid),"Invalid category rejected");
        Check(arctic_settings::CaptureConfig()==before,"Rejected load is atomic");
        auto invalidPriority=before;invalidPriority["settings"]["aim.hitboxPriority"]=3;
        Check(!arctic_settings::ApplyConfig(invalidPriority),"Invalid priority rejected");
        Check(arctic_settings::CaptureConfig()==before,"Priority rejection is atomic");
        auto invalidVisual=before;invalidVisual["settings"]["espBoxThickness"]=20.f;
        Check(!arctic_settings::ApplyConfig(invalidVisual),"Invalid visual thickness rejected");
        Check(arctic_settings::CaptureConfig()==before,"Visual settings rejection is atomic");
        auto invalidArrow=before;invalidArrow["settings"]["espOffscreenArrowSize"]=100.f;
        Check(!arctic_settings::ApplyConfig(invalidArrow),"Invalid arrow size rejected");
        Check(arctic_settings::CaptureConfig()==before,"Arrow rejection is atomic");
        auto legacy=before;legacy.erase("aimCategories");legacy["settings"]["aim.bone"]=2;legacy["settings"].erase("aim.hitboxes");
        for(const char* key:{"aim.overshoot","aim.tremor","aim.settle","aim.deadzone","aim.pitchLooseness","aim.maxTurnSpeed","aim.reactionJitter",
            "aim.hitboxPriority","aim.targetSwitchMargin","aim.showFovCircle",
            "espSnapOrigin","espBoxThickness","miscCrosshairSize","miscCrosshairThickness","miscShowClock",
            "espHealthBoxColour","espBoxGlow","espBoxGlowStrength","espSkeletonJoints",
            "espOffscreenArrows","espOffscreenDistance","espOffscreenArrowSize",
            "colour.offscreen.r","colour.offscreen.g","colour.offscreen.b","colour.offscreen.a"})legacy["settings"].erase(key);
        Check(arctic_settings::ApplyConfig(legacy),arctic_settings::configStatus.c_str());
        Check(aimSettings.hitboxes==4 && aimSettings.fov==24,"Legacy values migrate to Global");
        Check(aimSettings.hitboxPriority==0 && aimSettings.targetSwitchMargin==1.5f &&
            !aimSettings.showFovCircle,"Legacy aim options default safely");
        Check(espSnapOrigin==0 && espBoxThickness==1.f &&
            miscCrosshairSize==5.f && miscCrosshairThickness==1.5f && !miscShowClock,
            "Legacy visual and Misc controls use safe defaults");
        Check(!espHealthBoxColour && !espBoxGlow && !espSkeletonJoints &&
            espBoxGlowStrength==.45f && !espOffscreenArrows && !espOffscreenDistance &&
            espOffscreenArrowSize==13.f && espPalette.offscreen.x==1.f,
            "Legacy visual effects default off with canonical accent");
        for(const auto& category:aimProfiles.categories)Check(!category.enabled,"Legacy load clears stale overrides");
        soundEspEnabled=soundEspEnemies=true;soundEspFriendly=false;soundEspEnemyColour.x=.3f;
        const auto withSounds=arctic_settings::CaptureConfig();
        soundEspEnabled=soundEspEnemies=false;soundEspEnemyColour.x=1.f;
        Check(arctic_settings::ApplyConfig(withSounds),"Sound ESP config load");
        Check(soundEspEnabled&&soundEspEnemies&&!soundEspFriendly&&soundEspEnemyColour.x==.3f,"Sound ESP toggles and colours persist");
        auto oldSoundConfig=withSounds;
        for(const char* key:{"sound.enabled","sound.enemies","sound.friendly","sound.teammatesEnemies"})oldSoundConfig["settings"].erase(key);
        for(const char* prefix:{"colour.soundEnemy.","colour.soundFriendly."})for(const char* channel:{"r","g","b","a"})oldSoundConfig["settings"].erase(std::string(prefix)+channel);
        Check(arctic_settings::ApplyConfig(oldSoundConfig),"Legacy config without Sound ESP");
        Check(!soundEspEnabled&&!soundEspEnemies&&!soundEspFriendly,"Legacy Sound ESP defaults off");
        std::puts("PASS: inheritance, independent overrides, reset, Global edits, resolution, persistence, legacy migration and atomic rejection");
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"FAIL: %s\n",e.what());return 1;}
}
