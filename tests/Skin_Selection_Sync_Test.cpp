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
    db.skins.push_back(finish);db.byWeapon["weapon_mp9"]={0};
    skin_runtime::submit=Capture;
    auto& state=skin_changer::Get();state.perWeapon.clear();
    state.perWeapon["weapon_mp9"].skinId="test-finish";
    // Stored previews publish nothing until the explicit Apply helper is called.
    assert(requests.empty());
    assert(skin_changer::SubmitSelection("weapon_mp9",skin_runtime::Action::Select));
    assert(requests.size()==1 && requests.back().paintKit==999 && requests.back().team==0);
    state.perWeapon["weapon_mp9"].seed=777;assert(requests.size()==1);
    assert(skin_changer::SubmitSelection("weapon_mp9",skin_runtime::Action::Select));
    assert(requests.size()==2 && requests.back().seed==777);
    assert(skin_changer::SubmitSelection("weapon_mp9",skin_runtime::Action::Clear));
    assert(requests.size()==3 && requests.back().action==skin_runtime::Action::Clear);
    state.perWeapon["weapon_mp9"].skinId="missing";
    assert(!skin_changer::SubmitSelection("weapon_mp9",skin_runtime::Action::Select));
    assert(requests.size()==3);
    state.perWeapon.clear();assert(requests.size()==3);
    std::puts("PASS: saved previews and edits stay inactive; explicit Apply and Restore publish; unknown finishes are rejected");
}
