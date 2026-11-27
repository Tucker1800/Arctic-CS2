
#pragma once

#include "src/memory/LocalMemory.hpp"
#include "src/runtime/DiagnosticMode.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "third_party/lootline/ArcticLootlineAdapter.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>

namespace camera_runtime {
namespace {
using OverrideFn=void(__fastcall*)(void*,void*);
using CameraCommand=void(__fastcall*)();
OverrideFn original=nullptr;
CameraCommand enterThird=nullptr,enterFirst=nullptr;
void* hookAddress=nullptr;
bool installed=false;
ULONGLONG nextCameraAttempt=0;
std::atomic<bool> fovEnabled{false},thirdEnabled{false},stopping{false},ownsThird{false};
std::atomic<float> requestedFov{90.f};
std::atomic<const char*> status{"Camera: off"};
std::mutex callbackMutex;
uintptr_t boundClient=0;
int boundBuild=0;
uintptr_t cameraInputSlot=0;

template<class T> bool Read(uintptr_t address,T& value) {
    return address && local_memory::Read(address,&value,sizeof(value));
}
template<size_t N> bool Matches(uintptr_t address,const unsigned char (&expected)[N]) {
    unsigned char bytes[N]{};
    return local_memory::Read(address,bytes,N) && std::memcmp(bytes,expected,N)==0;
}
bool Call(CameraCommand command) {
    __try { command();return true; }
    __except(local_memory::Filter(GetExceptionCode())) {return false;}
}
void __fastcall OverrideView(void* self,void* setup) {
    if(runtime_diagnostics::Bypassed()) {original(self,setup);return;}
    std::lock_guard<std::mutex> lock(callbackMutex);
    const auto offsets=runtime_offsets::Current();
    bool alive=false,scoped=true;
    if(!stopping && offsets && offsets->build==boundBuild &&
       offsets->client==boundClient && boundClient==reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll"))) {
        const auto scopedField=offsets->fields.find("C_CSPlayerPawn::m_bIsScoped");
        const auto healthField=offsets->fields.find("C_BaseEntity::m_iHealth");
        const auto pawnField=offsets->globals.find("dwLocalPlayerPawn");
        uintptr_t pawn=0;
        int health=0;
        std::uint8_t zoom=1;
        alive=scopedField!=offsets->fields.end() && healthField!=offsets->fields.end() &&
            pawnField!=offsets->globals.end() && Read(boundClient+pawnField->second,pawn) && pawn &&
            Read(pawn+healthField->second,health) && health>0 && health<=100 &&
            Read(pawn+scopedField->second,zoom) && zoom<=1;
        scoped=zoom!=0;
    }
    const bool useThird=alive && !scoped && thirdEnabled;
    if(enterThird && enterFirst) {
        uintptr_t input=0;
        std::uint8_t third=0;
        if(Read(boundClient+cameraInputSlot,input) && input &&
           Read(input+build_compatibility::thirdPersonFlagOffset,third) && third<=1) {
            if(useThird && !third && Call(enterThird)) {
                if(Read(input+build_compatibility::thirdPersonFlagOffset,third) && third==1)ownsThird=true;
            } else if(!useThird && ownsThird) {
                if(!third || (Call(enterFirst) && Read(input+build_compatibility::thirdPersonFlagOffset,third) && !third))
                    ownsThird=false;
            }
        }
    }
    original(self,setup);
    if(alive && !scoped && fovEnabled && setup) {
        const auto address=reinterpret_cast<uintptr_t>(setup)+build_compatibility::renderFovOffset;
        float current=0.f;
        const float value=requestedFov.load();
        if(Read(address,current) && std::isfinite(current) && current>=1.f && current<=179.f)
            local_memory::Write(address,&value,sizeof(value));
    }
}
}

inline void SetOptions(bool fov,float degrees,bool third) {
    requestedFov=std::isfinite(degrees)?std::clamp(degrees,20.f,160.f):90.f;
    fovEnabled=fov;thirdEnabled=third;
}
inline const char* Status() { return status.load(); }

inline void Maintain() {
    if(stopping || installed || (!fovEnabled && !thirdEnabled))return;
    // A first attempt can run before the game has finished exposing its modules.
    // Throttle retries instead of permanently disabling the camera on one miss.
    const ULONGLONG now=GetTickCount64();
    if(now<nextCameraAttempt)return;
    nextCameraAttempt=now+2000;

    const auto offsets=runtime_offsets::Current();
    constexpr int updatedCameraBuild=14197;
    // Current build 14201 has a verified module fingerprint for movement, but
    // its camera RVAs have NOT been verified. Only bind its FOV hook if the
    // unique function signature AND embedded FOV field reference still match.
    const bool currentBuild=offsets && offsets->build==build_compatibility::movementGatherBuild;
    const bool knownBuild=offsets &&
        (offsets->build==build_compatibility::schemaLayoutBuild ||
         offsets->build==updatedCameraBuild ||
         offsets->build==build_compatibility::novemberUpdateBuild);
    if(!offsets || (!currentBuild && !knownBuild)) {
        status="Camera: native bindings unavailable for this build";return;
    }
    boundClient=offsets->client;
    boundBuild=offsets->build;
    if(!boundClient || boundClient!=reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll")) ||
       offsets->fields.find("C_CSPlayerPawn::m_bIsScoped")==offsets->fields.end()) {
        status="Camera: waiting for complete offsets";return;
    }

    if(currentBuild) {
        IMAGE_DOS_HEADER dos{};
        IMAGE_NT_HEADERS64 nt{};
        if(!Read(boundClient,dos) || dos.e_magic!=IMAGE_DOS_SIGNATURE ||
           dos.e_lfanew<=0 || dos.e_lfanew>4096 ||
           !Read(boundClient+dos.e_lfanew,nt) ||
           nt.Signature!=IMAGE_NT_SIGNATURE ||
           nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
           nt.FileHeader.TimeDateStamp!=0x6b04b843u ||
           nt.OptionalHeader.SizeOfImage!=0x2996000u) {
            status="Camera: unverified client module fingerprint";return;
        }
    }

    const bool november=boundBuild==build_compatibility::novemberUpdateBuild;
    const bool updated=boundBuild==updatedCameraBuild || november;
    const uintptr_t overrideRva=november ? 0xb929b0 :
        updated ? 0xb91f10 : build_compatibility::overrideViewOffset;
    const uintptr_t thirdRva=november ? 0xb59de0 :
        updated ? 0xb59340 : build_compatibility::enterThirdPersonOffset;
    const uintptr_t firstRva=november ? 0xb59d00 :
        updated ? 0xb59260 : build_compatibility::enterFirstPersonOffset;
    cameraInputSlot=november ? 0x2230210 :
        updated ? 0x222e170 : build_compatibility::cameraInputSlot;

    const auto target=M::FindPattern("client.dll",
        "4C 8B DC 49 89 4B 08 53 55 56 57 41 54 41 55 41 56 41 57 48 81 EC ? ? ? ? 41 0F 29 73 A8 48 8B F1");
    if(!target) {
        status="Camera: OverrideView signature not found or ambiguous";return;
    }
    constexpr unsigned char fovFieldRef[]={0x4c,0x8d,0xa3,0x98,0x04,0,0};
    if(currentBuild) {
        // The instruction displacement may move between patches. Resolve the
        // hook by the unique prologue, but accept it only if the exact field
        // access still occurs once within the same function's initial block.
        unsigned matches=0;
        for(uintptr_t delta=0x40;delta<=0x180;++delta)
            if(Matches(reinterpret_cast<uintptr_t>(target)+delta,fovFieldRef))++matches;
        if(matches!=1) {
            status="Camera: build 14201 FOV layout did not validate";return;
        }
    } else if(reinterpret_cast<uintptr_t>(target)!=boundClient+overrideRva ||
              !Matches(boundClient+overrideRva+0xa6,fovFieldRef)) {
        status="Camera: render FOV binding did not match";return;
    }

    // Keep third-person native calls restricted to the builds whose entry
    // bytes, shared command interface and ABI were audited. The current-build
    // FOV signature alone cannot establish command compatibility.
    enterThird=nullptr;
    enterFirst=nullptr;
    if(!currentBuild) {
        constexpr unsigned char thirdEntry[]={0x48,0x83,0xec,0x38,0x48,0x8b,0x0d};
        constexpr unsigned char firstEntry[]={0x48,0x83,0xec,0x28,0x48,0x8b,0x0d};
        const uintptr_t commandSlot=november ? 0x2552b50 :
            updated ? 0x254f4c0 : cameraInputSlot;
        const auto referencesCommandSlot=[&](uintptr_t rva) {
            std::int32_t displacement=0;
            return Read(boundClient+rva+7,displacement) &&
                static_cast<std::intptr_t>(rva+11)+displacement==
                    static_cast<std::intptr_t>(commandSlot);
        };
        if(Matches(boundClient+thirdRva,thirdEntry) &&
           Matches(boundClient+firstRva,firstEntry) &&
           referencesCommandSlot(thirdRva) && referencesCommandSlot(firstRva)) {
            enterThird=reinterpret_cast<CameraCommand>(boundClient+thirdRva);
            enterFirst=reinterpret_cast<CameraCommand>(boundClient+firstRva);
        }
    }

    hookAddress=target;
    if(MH_CreateHook(hookAddress,reinterpret_cast<void*>(OverrideView),
                     reinterpret_cast<void**>(&original))!=MH_OK) {
        status="Camera: hook creation failed";return;
    }
    if(MH_EnableHook(hookAddress)!=MH_OK) {
        MH_RemoveHook(hookAddress);
        status="Camera: hook activation failed";return;
    }
    installed=true;
    status=enterThird ? "Camera: FOV and third person ready" :
        "Camera: FOV ready; third person needs verified native bindings";
}

inline bool Stop() {
    stopping=true;
    if(!installed)return true;
    // Restore a third-person transition on the game thread before disabling.
    const auto deadline=GetTickCount64()+250;
    while(ownsThird && GetTickCount64()<deadline)Sleep(5);
    std::lock_guard<std::mutex> lock(callbackMutex);
    if(ownsThird)return false;
    const auto result=MH_DisableHook(hookAddress);
    return result==MH_OK || result==MH_ERROR_DISABLED;
}
}

