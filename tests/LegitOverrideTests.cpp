#include "src/aim/AimProfilesJson.hpp"
#include <cassert>
#include <iostream>
int main() {
    using namespace aim_profiles;
    Store store;
    store.global.aim.fov=20;
    for(int i=0;i<6;++i) {
        store.Enable(i,true);
        store.categories[i].settings.aim.fov=float(i+1);
        store.categories[i].settings.aim.smoothness=2;
    }
    for(bool unlocked:{false,true}) {
        store.globalOverride=unlocked;
        for(int i=0;i<6;++i)
            assert(store.Effective(static_cast<Category>(i)).aim.fov==(unlocked?float(i+1):20.f));
    }
    store.globalOverride=true;
    store.Enable(2,false);
    assert(store.Effective(Category::Rifles).aim.fov==20);
    store.Enable(2,true);
    assert(store.Effective(Category::Rifles).aim.fov==3);
    const auto saved=CaptureCategories(store);
    const auto loaded=ReadCategories(saved);
    for(int i=0;i<6;++i) assert(loaded[i].settings.aim.fov==float(i+1));
    assert(Read(Capture(store.global)).aim.leadScale==store.global.aim.leadScale);
    assert(store.Effective(Category::Unknown).aim.fov==20);
    std::cout<<"PASS: six category profiles, master lock, inheritance and persistence\n";
}
