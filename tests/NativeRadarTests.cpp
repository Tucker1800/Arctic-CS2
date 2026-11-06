#include "src/visuals/esp/NativeRadar.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
#include <map>
#include <vector>

int main() {
    for(const uintptr_t stride:{uintptr_t(0x70),uintptr_t(0x78)}) {
        std::map<uintptr_t,std::vector<unsigned char>> memory;
        const auto put=[&](uintptr_t at,const auto& value) {
            const auto* p=reinterpret_cast<const unsigned char*>(&value);
            memory[at]={p,p+sizeof(value)};
        };
        const auto read=[&](uintptr_t at,auto& value) {
            const auto it=memory.find(at);
            if(it==memory.end() || it->second.size()!=sizeof(value))return false;
            std::memcpy(&value,it->second.data(),sizeof(value));return true;
        };
        unsigned writes=0;bool canWrite=true;
        const auto write=[&](uintptr_t at,std::uint8_t value) {
            if(!canWrite)return false;
            put(at,value);++writes;return true;
        };
        constexpr uintptr_t list=0x10000,chunk=0x20000,local=0x30000;
        const native_radar::Fields fields{0x20,0x30,0x40,0x50,0x60,0x70};
        put(list+0x10,chunk);
        for(unsigned i=1;i<=5;++i) {
            const uintptr_t controller=0x40000+0x1000*i;
            const uintptr_t pawn=i==1?local:0x50000+0x1000*i;
            const uintptr_t scene=0x60000+0x1000*i;
            put(chunk+stride*i,controller);
            put(controller+fields.pawnHandle,std::uint32_t(9+i));
            put(chunk+stride*(9+i),pawn);
            put(pawn+fields.team,std::uint8_t(i<=2?2:3));
            put(pawn+fields.health,int(i==4?0:100));
            put(pawn+fields.scene,scene);
            put(scene+fields.dormant,std::uint8_t(i==5?1:0));
            put(pawn+fields.spotted,std::uint8_t(0));
        }
        assert(native_radar::FindStride(list,local,fields.pawnHandle,read)==stride);
        const auto first=native_radar::Mark(list,local,fields,read,write);
        assert(first.stride==stride && first.controllers==5 && first.eligible==1 && first.written==1);
        const auto second=native_radar::Mark(list,local,fields,read,write);
        assert(second.written==1 && writes==2); // Refresh an already true flag.
        const uintptr_t enemy=0x53000;
        std::uint8_t flag=0;
        assert(read(enemy+fields.spotted,flag) && flag==1);
        // Server overwrites are corrected on the next frame notification.
        put(enemy+fields.spotted,std::uint8_t(0));
        assert(native_radar::Mark(list,local,fields,read,write).written==1);
        canWrite=false;
        assert(native_radar::Mark(list,local,fields,read,write).written==0);
        assert(native_radar::FindStride(list,0xdeadbeef,fields.pawnHandle,read)==0);
        // Conflicting layouts must not lead to a guessed write.
        const auto other=stride==0x70?uintptr_t(0x78):uintptr_t(0x70);
        put(chunk+other,uintptr_t(0x41000));
        put(chunk+other*10,local);
        assert(native_radar::FindStride(list,local,fields.pawnHandle,read)==0);
    }
    std::cout<<"Native radar frame refresh, filtering, and stride checks passed\n";
}
