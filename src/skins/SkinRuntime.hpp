#pragma once
#include <string>
#include <cstdint>
namespace skin_runtime {
struct CurrentItem {
    bool valid=false;
    std::uint16_t definition=0;
    int paintKit=0,seed=0;
    float wear=0;
    bool statTrak=false;
    std::string name;
};
CurrentItem Current();
std::uint16_t DefinitionIndex(const std::string& id);
enum class Action {Add,Remove,Select,Clear,MusicAdd,MusicRemove};
struct ItemRequest {
    Action action=Action::Add;
    std::string weaponId,skinId,name;
    int paintKit=0,seed=0,rarity=1;
    int musicKit=0; // Music-kit attribute ID (not item definition index).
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
