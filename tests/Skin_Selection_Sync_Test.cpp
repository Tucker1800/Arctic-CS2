#include "../src/menu/Skin_Changer.h"
#include <cassert>
#include <cstdio>
static std::vector<skin_runtime::ItemRequest> requests;
static void Capture(skin_runtime::ItemRequest request){requests.push_back(std::move(request));}
int main() {
    auto& db=cs2_catalogue::Get();db.weapons.clear();db.skins.clear();db.byWeapon.clear();
    db.weapons.push_back({"weapon_mp9","MP9","SMGs",""});
    cs2_catalogue::Skin finish;finish.id="test-finish";finish.weaponId="weapon_mp9";
    finish.name="MP9 | Starlight Protector";finish.paintIndex="999";
    finish.hasWearRange=true;finish.minFloat=.08f;finish.maxFloat=.7f;
    db.skins.push_back(finish);db.byWeapon["weapon_mp9"]={0};
    skin_runtime::submit=Capture;
    auto& state=skin_changer::Get();state.perWeapon.clear();
    state.perWeapon["weapon_mp9"].skinId="test-finish";
    // No Render call, click or open skin page: a saved profile is enough.
    skin_changer::SyncLiveSelections();assert(requests.size()==1);
    assert(requests[0].paintKit==999 && requests[0].weaponId=="weapon_mp9" && requests[0].team==0 && requests[0].wear==.08f);
    skin_changer::SyncLiveSelections();assert(requests.size()==1);
    state.perWeapon["weapon_mp9"].seed=777;skin_changer::SyncLiveSelections();
    assert(requests.size()==2 && requests.back().seed==777);
    state.perWeapon.clear();skin_changer::SyncLiveSelections();
    assert(requests.size()==3 && requests.back().action==skin_runtime::Action::Clear);
    std::puts("PASS: saved selection publishes without clicks or menu rendering, global team selection, edit updates and profile clearing");
}
