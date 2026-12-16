#pragma once
#include <cstdint>
#include <initializer_list>
#include <string>
namespace native_radar {
void Configure(bool enabled);
bool Enabled();
void TickGameThread();
std::string Status();
struct Fields {uintptr_t pawnHandle=0,health=0,team=0,scene=0,dormant=0,spotted=0;};
struct Sample {unsigned controllers=0,eligible=0,written=0;uintptr_t stride=0;};
template<class Read>
uintptr_t Resolve(uintptr_t list,unsigned index,uintptr_t stride,Read read) {
    index&=0x7fff;
    uintptr_t chunk=0,entity=0;
    if(!list || !index || !read(list+0x10+8*(index>>9),chunk) || !chunk ||
        !read(chunk+stride*(index&0x1ff),entity))return 0;
    return entity;
}
// Select the slot size only when the actual local controller resolves to the
// actual local pawn. Ambiguous layouts are rejected rather than guessed.
template<class Read>
uintptr_t FindStride(uintptr_t list,uintptr_t local,uintptr_t pawnHandle,Read read) {
    uintptr_t found=0;
    for(const uintptr_t stride:{uintptr_t(0x70),uintptr_t(0x78)}) {
        bool matches=false;
        for(unsigned i=1;i<=64;++i) {
            const auto controller=Resolve(list,i,stride,read);
            std::uint32_t handle=0;
            if(controller && read(controller+pawnHandle,handle) && handle && handle!=0xffffffffu &&
                Resolve(list,handle,stride,read)==local) {matches=true;break;}
        }
        if(matches) {if(found)return 0;found=stride;}
    }
    return found;
}
template<class Read,class Write>
Sample Mark(uintptr_t list,uintptr_t local,const Fields& fields,Read read,Write write) {
    Sample result;
    std::uint8_t localTeam=0;
    if(!local || !read(local+fields.team,localTeam) || (localTeam!=2 && localTeam!=3))return result;
    result.stride=FindStride(list,local,fields.pawnHandle,read);
    if(!result.stride)return result;
    for(unsigned i=1;i<=64;++i) {
        const auto controller=Resolve(list,i,result.stride,read);
        std::uint32_t handle=0,latest=0;
        if(!controller || !read(controller+fields.pawnHandle,handle) || !handle || handle==0xffffffffu)continue;
        ++result.controllers;
        const auto pawn=Resolve(list,handle,result.stride,read);
        int health=0;
        std::uint8_t team=0,dormant=1;
        uintptr_t scene=0;
        if(!pawn || pawn==local || !read(pawn+fields.health,health) || health<=0 || health>100 ||
            !read(pawn+fields.team,team) || (team!=2 && team!=3) || team==localTeam ||
            !read(pawn+fields.scene,scene) || !scene || !read(scene+fields.dormant,dormant) || dormant!=0 ||
            !read(controller+fields.pawnHandle,latest) || latest!=handle ||
            Resolve(list,latest,result.stride,read)!=pawn)continue;
        ++result.eligible;
        // Always refresh. The server owns the flag lifetime; no restoration.
        if(write(pawn+fields.spotted,std::uint8_t(1)))++result.written;
    }
    return result;
}
}
