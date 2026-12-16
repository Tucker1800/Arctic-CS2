#pragma once
#include "src/visuals/chams/ChamsPrimitives.hpp"
#include <algorithm>
#include <array>
#include <vector>

namespace chams {
inline bool ShouldProcessSort(bool enabled,bool hidden,bool fresh,bool haveTargets,unsigned count) {
    return enabled && hidden && fresh && haveTargets && count>=2 && count<=65536;
}
struct PassMaterials {
    std::array<uintptr_t,12> visible{}, hidden{};
    static bool Contains(const std::array<uintptr_t,12>& items,uintptr_t value) {
        return value && std::find(items.begin(),items.end(),value)!=items.end();
    }
    bool HasHidden() const {return std::any_of(hidden.begin(),hidden.end(),[](uintptr_t value){return value!=0;});}
};


// Preserve relative order and every field within each group.
inline bool OrderPasses(std::vector<Primitive>& entries,const PassMaterials& materials) {
    std::vector<uintptr_t> hiddenScenes;
    bool hasVisible=false;
    for(const auto& entry:entries) {
        if(PassMaterials::Contains(materials.hidden,entry.material)) hiddenScenes.push_back(entry.scene);
        hasVisible|=PassMaterials::Contains(materials.visible,entry.material);
    }
    if(hiddenScenes.empty() && !hasVisible) return false;
    std::sort(hiddenScenes.begin(),hiddenScenes.end());
    hiddenScenes.erase(std::unique(hiddenScenes.begin(),hiddenScenes.end()),hiddenScenes.end());
    auto group=[&](const Primitive& entry) {
        if(PassMaterials::Contains(materials.hidden,entry.material)) return entry.material==materials.hidden[2]?2:1;
        // Hidden-only mode still needs the original foreground model last.
        if(PassMaterials::Contains(materials.visible,entry.material) ||
           (entry.scene && std::binary_search(hiddenScenes.begin(),hiddenScenes.end(),entry.scene))) return entry.material==materials.visible[2]?4:3;
        return 0;
    };
    if(std::is_sorted(entries.begin(),entries.end(),[&](const auto& a,const auto& b){return group(a)<group(b);})) return false;
    std::stable_sort(entries.begin(),entries.end(),[&](const auto& a,const auto& b){return group(a)<group(b);});
    return true;
}
}
