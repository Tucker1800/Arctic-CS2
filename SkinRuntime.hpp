#pragma once
#include <string>
#include <cstdint>
namespace skin_runtime {
enum class Action {Add,Remove,Select,Clear};
struct ItemRequest {
    Action action=Action::Add;
    std::string weaponId,skinId,name;
    int paintKit=0,seed=0,rarity=1;
    float wear=.07f;
    bool statTrak=false,equip=false;
    int team=2;
};
inline void (*submit)(ItemRequest)=nullptr;
inline std::string (*statusProvider)()=nullptr;
void Queue(ItemRequest request);
void Update();
bool Stop();
std::string Status();
}
