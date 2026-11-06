#include "src/skins/SkinApplyCore.hpp"
#include <array>
#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>

int main() {
    using namespace skin_core;
    assert(SelectionKey(42)==SelectionKey(507));
    assert(SelectionKey(59)==SelectionKey(526));
    assert(SelectionKey(7)==7);
    assert(StageMatches(6,false) && !StageMatches(6,true));
    assert(StageMatches(7,true) && !StageMatches(7,false));
    // The host overwrites a knife model during its render-end callback.
    int model = 0, originalCalls = 0, finishCalls = 0;
    auto host = [&] {model = 1;++originalCalls;};
    auto finishModel = [&] {model = 2;++finishCalls;return true;};
    assert(DispatchFrame(KnifeStage,true,host,finishModel));
    assert(model==2 && originalCalls==1 && finishCalls==1);
    // Gun materials must already be available when the host renders them.
    model=0;originalCalls=0;finishCalls=0;
    assert(DispatchFrame(GunStage,true,[&] {assert(model==2);++originalCalls;},finishModel));
    assert(originalCalls==1 && finishCalls==1);
    originalCalls=0;finishCalls=0;
    assert(DispatchFrame(KnifeStage,false,host,finishModel));
    assert(originalCalls==1 && finishCalls==0);
    originalCalls=0;
    assert(!DispatchFrame(GunStage,true,host,[] {return false;}));
    assert(originalCalls==1);
    originalCalls=0;
    assert(!DispatchFrame(KnifeStage,true,host,[] {return false;}));
    assert(originalCalls==1);
    assert(KnifeModel(507) && std::strstr(KnifeModel(507),"knife_karambit"));
    assert(!KnifeModel(999));
    assert(SubclassToken(42)==0x1193f9e4u);
    assert(SubclassToken(507)==0x6733320eu);
    assert(SubclassToken(515)==0x50aff643u);
    assert(SubclassToken(526)==0xe5326a34u);
    std::array<unsigned char,10000> memory;
    memory.fill(0xab);
    constexpr uintptr_t weapon=100,item=2000;
    Finish finish;
    finish.id=0x12345678abcdef01ull;finish.account=1234;finish.definition=507;
    finish.quality=9;finish.paint=344;finish.seed=5;finish.wear=.15f;
    std::vector<uintptr_t> order;
    const auto write=[&](uintptr_t address,const auto& value) {
        assert(address+sizeof(value)<=memory.size());
        std::memcpy(memory.data()+address,&value,sizeof(value));
        order.push_back(address);return true;
    };
    assert(WriteFinish(weapon,item,finish,write));
    assert(order.back()==item+464);
    std::uint16_t definition=0;std::int32_t quality=0;
    std::uint32_t account=0,high=0;
    std::memcpy(&definition,memory.data()+item+442,2);
    std::memcpy(&quality,memory.data()+item+444,4);
    std::memcpy(&account,memory.data()+item+472,4);
    std::memcpy(&high,memory.data()+item+464,4);
    assert(definition==507 && quality==9 && account==1234 && high==0xffffffffu);
    assert(memory[item+441]==0xab && memory[item+448]==0xab);
    // A failed attribute write must stop before publishing IDHigh.
    order.clear();
    const auto fail=[&](uintptr_t address,const auto& value) {
        if(address==item+528)return false;
        return write(address,value);
    };
    assert(!WriteFinish(weapon,item,finish,fail));
    for(const auto address:order)assert(address!=item+464);
    std::cout<<"Skin selection, stage, field width, and publication order checks passed\n";
}
