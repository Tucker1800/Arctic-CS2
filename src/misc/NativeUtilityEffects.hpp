#pragma once
#include <windows.h>
#include <atomic>
#include <array>
#include <cmath>
#include "src/memory/LocalMemory.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "third_party/lootline/ArcticLootlineAdapter.hpp"

// Reconstructed from HVHGOD's HUD lifetime and local-light routines.
// Their signature matches are required before any native call.
namespace native_utilities {
inline std::atomic<bool> preserve{false}, lighting{false};
inline std::atomic<const char*> killfeedStatus{"Keep killfeed: off"}, lightStatus{"Dynamic light: off"};
using FindHud = uintptr_t(__fastcall*)(const char*);
using AllocateLight = uintptr_t(__fastcall*)(uintptr_t, int, int);
using CurrentTime = void(__fastcall*)(float*, int);
inline FindHud findHud=nullptr;
inline AllocateLight allocateLight=nullptr;
inline CurrentTime currentTime=nullptr;
inline uintptr_t managerSlot=0, clientModule=0, hud=0;
inline std::atomic<uintptr_t> light{0};
inline float originalLifetime=0;
inline std::atomic<bool> ownsLifetime{false};
inline ULONGLONG retryAt=0;

template<class T> bool Read(uintptr_t at,T& out) {return local_memory::Read(at,&out,sizeof(out));}
template<class T> bool Write(uintptr_t at,const T& value) {return local_memory::Write(at,&value,sizeof(value));}
inline uintptr_t Hud() {
    __try {return findHud ? findHud("CCSGO_HudDeathNotice") : 0;}
    __except(local_memory::Filter(GetExceptionCode())) {return 0;}
}
inline uintptr_t NewLight(uintptr_t manager) {
    __try {return allocateLight ? allocateLight(manager,0x564c4954,0) : 0;}
    __except(local_memory::Filter(GetExceptionCode())) {return 0;}
}
inline bool Time(float& out) {
    __try {if(!currentTime)return false;currentTime(&out,0);return true;}
    __except(local_memory::Filter(GetExceptionCode())) {return false;}
}
inline void Restore() {
    float value=0;
    if(ownsLifetime && Hud()==hud && Read(hud+0x58,value) && value==1000.f)
        Write(hud+0x58,originalLifetime);
    ownsLifetime=false;hud=0;
    // The allocated light expires naturally after the final short lifetime.
    light=0;
}
inline void Configure(bool feed,bool localLight) {preserve=feed;lighting=localLight;}
inline bool NeedsTick() {return preserve || lighting || ownsLifetime || light;}
inline void Tick() {
    const auto offsets=runtime_offsets::Current();
    const auto module=reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll"));
    if(!offsets || offsets->client!=module)return;
    if(clientModule!=module) {
        findHud=nullptr;allocateLight=nullptr;currentTime=nullptr;managerSlot=0;
        ownsLifetime=false;hud=light=0;clientModule=module;retryAt=0;
    }
    const auto now=GetTickCount64();
    if(now>=retryAt && ((preserve && !findHud) || (lighting && (!allocateLight || !currentTime)))) {
        retryAt=now+5000;
        if(preserve && !findHud)
            findHud=reinterpret_cast<FindHud>(M::FindPattern("client.dll",Patterns::FindHudElement));
        if(lighting && !allocateLight) {
            const auto code=M::FindPattern("client.dll",
                "48 8B D9 45 33 C0 48 8B 0D ? ? ? ? BA 01 00 00 00 E8 ? ? ? ? 8B 0B");
            std::int32_t relative=0;
            if(code && Read(reinterpret_cast<uintptr_t>(code)+9,relative))
                managerSlot=reinterpret_cast<uintptr_t>(code)+13+relative;
            if(code && Read(reinterpret_cast<uintptr_t>(code)+19,relative))
                allocateLight=reinterpret_cast<AllocateLight>(reinterpret_cast<uintptr_t>(code)+23+relative);
        }
        if(lighting && !currentTime)
            currentTime=reinterpret_cast<CurrentTime>(M::FindPattern("client.dll",
                "40 53 48 83 EC 20 48 8B D9 85 D2 74 1A 48 8B 05 ? ? ? ? F3 0F 10 48 30"));
    }
    const auto currentHud=Hud();
    if(!preserve) {
        if(ownsLifetime)Restore();
        killfeedStatus="Keep killfeed: off";
    } else if(!currentHud) {
        killfeedStatus="Keep killfeed: waiting for HUD";
    } else {
        if(hud!=currentHud) {hud=currentHud;ownsLifetime=false;}
        float value=0;
        if(Read(hud+0x58,value) && std::isfinite(value) && value>=0 && value<=10000) {
            if(!ownsLifetime)originalLifetime=value;
            ownsLifetime=Write(hud+0x58,1000.f);
            killfeedStatus=ownsLifetime?"Keep killfeed: active":"Keep killfeed: lifetime write failed";
        }
    }
    if(!lighting) {light=0;lightStatus="Dynamic light: off";return;}
    uintptr_t manager=0,pawn=0,node=0;
    int health=0;
    const auto sceneOffset=offsets->OptionalField("C_BaseEntity::m_pGameSceneNode");
    const auto originOffset=offsets->OptionalField("CGameSceneNode::m_vecAbsOrigin");
    const auto healthOffset=offsets->OptionalField("C_BaseEntity::m_iHealth");
    const auto pawnOffset=offsets->Global("dwLocalPlayerPawn");
    if(!allocateLight || !currentTime || !managerSlot || !Read(managerSlot,manager) || !manager ||
       !sceneOffset || !originOffset || !healthOffset || !pawnOffset ||
       !Read(module+pawnOffset,pawn) || !pawn || !Read(pawn+healthOffset,health) || health<=0 ||
       !Read(pawn+sceneOffset,node) || !node) {
        light=0;lightStatus="Dynamic light: waiting for native bindings/player";return;
    }
    struct Payload {float x,y,z,radius;std::array<unsigned char,4> colour;float die,decay;};
    static_assert(sizeof(Payload)==28);
    Payload payload{};
    struct Origin {float x,y,z;} origin{};
    float time=0;
    if(!Read(node+originOffset,origin) || !Time(time) || !std::isfinite(time) ||
       !std::isfinite(origin.x) || !std::isfinite(origin.y) || !std::isfinite(origin.z))return;
    payload={origin.x,origin.y,origin.z+40.f,240.f,{90,160,255,0},time+.15f,0.f};
    // Reacquire by stable key rather than retain a pointer through allocator reuse.
    light=NewLight(manager);
    lightStatus=light && Write(light.load()+4,payload)?"Dynamic light: active":"Dynamic light: update failed";
}
}
