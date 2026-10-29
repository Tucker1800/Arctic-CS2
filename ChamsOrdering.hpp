#pragma once
#include "ChamsPrimitives.hpp"
#include <algorithm>
#include <array>
#include <vector>

namespace chams {
struct PassMaterials {
    std::array<uintptr_t,3> visible{}, hidden{};
    static bool Contains(const std::array<uintptr_t,3>& items,uintptr_t value) {
        return value && std::find(items.begin(),items.end(),value)!=items.end();
    }
};
// Generation order is not draw order: apply this AFTER the engine's material sort.
// Keep world geometry first, hidden player passes next and foreground passes last.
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
        if(PassMaterials::Contains(materials.hidden,entry.material)) return 1;
        // Hidden-only mode still needs the original foreground model last.
        if(PassMaterials::Contains(materials.visible,entry.material) ||
           (entry.scene && std::binary_search(hiddenScenes.begin(),hiddenScenes.end(),entry.scene))) return 2;
        return 0;
    };
    if(std::is_sorted(entries.begin(),entries.end(),[&](const auto& a,const auto& b){return group(a)<group(b);})) return false;
    auto first=std::stable_partition(entries.begin(),entries.end(),[&](const auto& entry){return group(entry)==0;});
    std::stable_partition(first,entries.end(),[&](const auto& entry){return group(entry)==1;});
    return true;
}
}
