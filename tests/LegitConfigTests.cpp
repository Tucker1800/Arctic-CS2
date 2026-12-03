#include "src/settings/Settings.hpp"
#include "src/menu/Menu_State.hpp"
#include <cassert>
#include <iostream>
int main() {
    using namespace arctic_menu;
    using namespace arctic_settings;
    aimProfiles.globalOverride=true;
    aimProfiles.Enable(2,true);
    aimProfiles.categories[2].settings.aim.fov=7;
    auto saved=CaptureConfig();
    aimProfiles={};
    if(!ApplyConfig(saved)) { std::cerr<<configStatus<<'\n';return 1; }
    assert(aimProfiles.globalOverride);
    assert(aimProfiles.Effective(aim_profiles::Category::Rifles).aim.fov==7);
    assert(CaptureConfig()==saved);
    saved.erase("aimGlobalOverride");
    assert(ApplyConfig(saved));
    assert(aimProfiles.globalOverride && aimProfiles.categories[2].enabled);
    saved["aimGlobalOverride"]=false;
    assert(ApplyConfig(saved));
    assert(aimProfiles.Effective(aim_profiles::Category::Rifles).aim.fov==aimProfiles.global.aim.fov);
    std::cout<<"PASS: full config round-trip, legacy category migration and disabled master inheritance\n";
}
