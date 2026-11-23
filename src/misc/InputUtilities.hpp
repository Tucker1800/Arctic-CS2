#pragma once
#include <windows.h>
#include "src/memory/LocalMemory.hpp"
#include "src/memory/RuntimeOffsets.hpp"

namespace input_utilities {
inline uintptr_t lastPawn=0;
inline std::uint32_t lastWeapon=0;
inline int lastShots=-1, switchPhase=0;
inline bool jumpOwned=false, throwKeyWasDown=false;
inline ULONGLONG switchAt=0, releaseAt=0;
inline DWORD releaseButtons=0;
inline const char* status="Input utilities: off";

inline bool Key(WORD key,bool up) {
    INPUT input{};input.type=INPUT_KEYBOARD;input.ki.wVk=key;
    input.ki.dwFlags=up?KEYEVENTF_KEYUP:0;
    return SendInput(1,&input,sizeof(input))==1;
}
inline bool LastWeapon() {
    if(!Key('Q',false))return false;
    return Key('Q',true);
}
inline void Reset() {
    if(jumpOwned)Key(VK_SPACE,true);
    jumpOwned=false;releaseAt=0;releaseButtons=0;switchPhase=0;
    lastPawn=0;lastWeapon=0;lastShots=-1;throwKeyWasDown=(GetAsyncKeyState('V')&0x8000)!=0;
}
template<class T> bool Read(uintptr_t address,T& value) {
    return local_memory::Read(address,&value,sizeof(value));
}
inline uintptr_t Resolve(uintptr_t list,std::uint32_t handle) {
    if(!list || handle==0xffffffffu || !handle)return 0;
    uintptr_t chunk=0,entity=0;const auto index=handle&0x7fff;
    if(Read(list+16+8*(index>>9),chunk) && chunk)Read(chunk+112*(index&511),entity);
    return entity;
}
inline void Update(HWND window,bool blocked,bool quickSwitch,bool superToss) {
    if(blocked || !window || GetForegroundWindow()!=window || (!quickSwitch && !superToss)) {
        Reset();status="Input utilities: paused";return;
    }
    const auto offsets=runtime_offsets::Current();
    uintptr_t pawn=0,list=0,services=0;
    std::uint32_t handle=0;std::uint16_t definition=0;int health=0,shots=0;
    const auto field=[&](const char* name){return offsets?offsets->OptionalField(name):0;};
    const auto healthOffset=field("C_BaseEntity::m_iHealth");
    const auto serviceOffset=field("C_BasePlayerPawn::m_pWeaponServices");
    const auto activeOffset=field("CPlayer_WeaponServices::m_hActiveWeapon");
    const auto managerOffset=field("C_EconEntity::m_AttributeManager");
    const auto itemOffset=field("C_AttributeContainer::m_Item");
    const auto definitionOffset=field("C_EconItemView::m_iItemDefinitionIndex");
    if(!offsets || offsets->client!=reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll")) ||
       !healthOffset || !serviceOffset || !activeOffset || !managerOffset || !itemOffset || !definitionOffset ||
       !offsets->Global("dwLocalPlayerPawn") || !offsets->Global("dwEntityList") ||
       !Read(offsets->client+offsets->Global("dwLocalPlayerPawn"),pawn) || !pawn ||
       !Read(pawn+healthOffset,health) || health<=0 ||
       !Read(offsets->client+offsets->Global("dwEntityList"),list) ||
       !Read(pawn+serviceOffset,services) || !services || !Read(services+activeOffset,handle)) {
        Reset();status="Input utilities: waiting for player/item schema";return;
    }
    const auto weapon=Resolve(list,handle);
    if(!weapon || !Read(weapon+managerOffset+itemOffset+definitionOffset,definition)) {Reset();return;}
    const auto now=GetTickCount64();
    if(lastPawn!=pawn)Reset();
    if(jumpOwned) {
        if(!superToss || (definition<43 || definition>48)) {Reset();return;}
        if(now>=releaseAt) {
            INPUT input{};input.type=INPUT_MOUSE;input.mi.dwFlags=releaseButtons;
            if(SendInput(1,&input,sizeof(input))!=1)status="Super Toss: grenade release failed";
            else status="Super Toss: jump-throw sent";
            Key(VK_SPACE,true);jumpOwned=false;releaseAt=0;
        }
    }
    const bool throwDown=(GetAsyncKeyState('V')&0x8000)!=0;
    if(superToss && throwDown && !throwKeyWasDown && !jumpOwned) {
        std::uint32_t flags=0;bool pin=false;
        const auto flagsOffset=field("C_BaseEntity::m_fFlags");
        const auto pinOffset=field("C_BaseCSGrenade::m_bPinPulled");
        const DWORD buttons=((GetAsyncKeyState(VK_LBUTTON)&0x8000)?MOUSEEVENTF_LEFTUP:0) |
                            ((GetAsyncKeyState(VK_RBUTTON)&0x8000)?MOUSEEVENTF_RIGHTUP:0);
        if(definition>=43 && definition<=48 && flagsOffset && pinOffset && buttons &&
           !(GetAsyncKeyState(VK_SPACE)&0x8000) && Read(pawn+flagsOffset,flags) && (flags&1) &&
           Read(weapon+pinOffset,pin) && pin && Key(VK_SPACE,false)) {
            jumpOwned=true;releaseButtons=buttons;releaseAt=now+20;
            status="Super Toss: jumping";
        } else status="Super Toss: hold a primed grenade while grounded, then press V";
    }
    throwKeyWasDown=throwDown;
    const auto shotsOffset=field("C_CSPlayerPawn::m_iShotsFired");
    const bool sniper=definition==9 || definition==40;
    if(!quickSwitch || !sniper || !shotsOffset) {switchPhase=0;lastShots=-1;}
    else if(Read(pawn+shotsOffset,shots)) {
        if(!switchPhase && lastPawn==pawn && lastWeapon==handle && lastShots>=0 && shots>lastShots) {
            if(LastWeapon()) {switchPhase=1;switchAt=now+120;status="Quick Switch: switched";}
        }
        lastShots=shots;
    }
    // Return once after switching to the previous weapon. Manual weapon keys cancel it.
    if(switchPhase && now>=switchAt) {
        if(quickSwitch && !(GetAsyncKeyState('1')&0x8000) && !(GetAsyncKeyState('2')&0x8000) &&
           !(GetAsyncKeyState('3')&0x8000) && !(GetAsyncKeyState('Q')&0x8000))LastWeapon();
        switchPhase=0;
    }
    lastPawn=pawn;lastWeapon=handle;
}
}
