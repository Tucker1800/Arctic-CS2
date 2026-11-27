#pragma once

#include "src/memory/LocalMemory.hpp"
#include "src/runtime/DiagnosticMode.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "third_party/lootline/ArcticLootlineAdapter.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>

namespace camera_runtime {
namespace {

// The game camera FOV comes from a float-returning getter. Writing 0x498 into
// CViewSetup was incorrect: that offset is used by orthographic view bounds.
// Never mutate arbitrary CViewSetup fields to implement the FOV slider.
using FovGetter = float(__fastcall*)(uintptr_t);
// Preserve all five parameters when forwarding OverrideView to the game.
// CS2 uses the fifth argument on the stack; forwarding only two can corrupt it.
using OverrideFn = void(__fastcall*)(void*,void*,std::uint64_t,std::uint64_t,unsigned long);
using CameraCommand = void(__fastcall*)();

FovGetter originalFov = nullptr;
OverrideFn originalView = nullptr;
CameraCommand enterThird = nullptr, enterFirst = nullptr;
void* fovHookAddress = nullptr;
void* viewHookAddress = nullptr;
bool fovInstalled = false, viewInstalled = false;
ULONGLONG nextCameraAttempt = 0;
std::atomic<bool> fovEnabled{false}, thirdEnabled{false}, stopping{false}, ownsThird{false};
std::atomic<float> requestedFov{90.f};
std::atomic<const char*> status{"Camera: off"};
std::mutex callbackMutex;
// Hooks read these from another thread; do not race the worker on retries.
std::atomic<uintptr_t> boundClient{0};
std::atomic<int> boundBuild{0};
uintptr_t cameraInputSlot = 0;

template<class T> bool Read(uintptr_t address,T& value) {
    return address && local_memory::Read(address,&value,sizeof(value));
}
template<size_t N> bool Matches(uintptr_t address,const unsigned char (&expected)[N]) {
    unsigned char bytes[N]{};
    return local_memory::Read(address,bytes,N) && std::memcmp(bytes,expected,N)==0;
}
bool Call(CameraCommand command) {
    __try {command();return true;}
    __except(local_memory::Filter(GetExceptionCode())) {return false;}
}

bool LocalPlayerUnscoped(const runtime_offsets::Snapshot& offsets) {
    const auto health=offsets.OptionalField("C_BaseEntity::m_iHealth");
    const auto scoped=offsets.OptionalField("C_CSPlayerPawn::m_bIsScoped");
    const auto pawnSlot=offsets.globals.find("dwLocalPlayerPawn");
    if(!health || !scoped || pawnSlot==offsets.globals.end())return false;
    uintptr_t pawn=0;
    int hp=0;
    std::uint8_t zoom=1;
    return Read(offsets.client+pawnSlot->second,pawn) && pawn &&
        Read(pawn+health,hp) && hp>0 && hp<=100 &&
        Read(pawn+scoped,zoom) && zoom==0;
}

float __fastcall GetRenderFov(uintptr_t camera) {
    const float gameFov=originalFov ? originalFov(camera) : 90.f;
    if(stopping || !fovEnabled || runtime_diagnostics::Bypassed() ||
       !std::isfinite(gameFov) || gameFov<1.f || gameFov>179.f)
        return gameFov;
    const auto offsets=runtime_offsets::Current();
    if(!offsets || offsets->build!=boundBuild || offsets->client!=boundClient ||
       boundClient!=reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll")) ||
       !LocalPlayerUnscoped(*offsets))
        return gameFov;
    return requestedFov.load(std::memory_order_relaxed);
}

void __fastcall OverrideView(void* self,void* setup,std::uint64_t arg3,
                             std::uint64_t arg4,unsigned long arg5) {
    if(!originalView)return;
    if(runtime_diagnostics::Bypassed()) {
        originalView(self,setup,arg3,arg4,arg5);return;
    }
    std::lock_guard<std::mutex> lock(callbackMutex);
    const auto offsets=runtime_offsets::Current();
    const bool valid=!stopping && offsets && offsets->build==boundBuild &&
        offsets->client==boundClient &&
        boundClient==reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll"));
    const bool useThird=valid && LocalPlayerUnscoped(*offsets) && thirdEnabled;
    if(enterThird && enterFirst) {
        uintptr_t input=0;
        std::uint8_t third=0;
        if(Read(boundClient+cameraInputSlot,input) && input &&
           Read(input+build_compatibility::thirdPersonFlagOffset,third) && third<=1) {
            if(useThird && !third && Call(enterThird)) {
                if(Read(input+build_compatibility::thirdPersonFlagOffset,third) && third==1)
                    ownsThird=true;
            } else if(!useThird && ownsThird) {
                if(!third || (Call(enterFirst) &&
                    Read(input+build_compatibility::thirdPersonFlagOffset,third) && !third))
                    ownsThird=false;
            }
        }
    }
    originalView(self,setup,arg3,arg4,arg5);
}

bool KnownLegacyCamera(int build) {
    return build==build_compatibility::schemaLayoutBuild ||
           build==14197 || build==build_compatibility::novemberUpdateBuild;
}

// The build-14201 camera entry points are not verified. Restrict its getter
// discovery to the exact locally audited client binary identity; later builds
// must be revalidated rather than inheriting this permit.
bool SupportedBuild(const runtime_offsets::Snapshot& offsets) {
    if(KnownLegacyCamera(offsets.build))return true;
    if(offsets.build!=build_compatibility::movementGatherBuild)return false;
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    return Read(offsets.client,dos) && dos.e_magic==IMAGE_DOS_SIGNATURE &&
        dos.e_lfanew>0 && dos.e_lfanew<=4096 &&
        Read(offsets.client+dos.e_lfanew,nt) &&
        nt.Signature==IMAGE_NT_SIGNATURE &&
        nt.OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR64_MAGIC &&
        nt.FileHeader.TimeDateStamp==0x6b04b843u &&
        nt.OptionalHeader.SizeOfImage==0x2996000u;
}

bool InstallFov() {
    // GetRenderFov is a float-returning member: do not reuse the unrelated
    // OverrideView hook or write the ortho-top field at setup + 0x498.
    const auto target=M::FindPattern("client.dll",
        "40 53 48 83 EC ? 48 8B D9 E8 ? ? ? ? 48 85 C0 74 ? 48 8B C8 48 83 C4");
    if(!target) {
        status="Camera: GetRenderFov signature missing or ambiguous";return false;
    }
    fovHookAddress=target;
    if(MH_CreateHook(target,reinterpret_cast<void*>(GetRenderFov),
                     reinterpret_cast<void**>(&originalFov))!=MH_OK) {
        status="Camera: FOV hook creation failed";return false;
    }
    if(MH_EnableHook(target)!=MH_OK) {
        MH_RemoveHook(target);
        status="Camera: FOV hook activation failed";return false;
    }
    fovInstalled=true;
    return true;
}

bool InstallThirdPerson(int build) {
    // Native input/camera transitions are verified only for 14196-14198.
    // Do not reuse their RVAs or structure offsets in later builds.
    if(!KnownLegacyCamera(build)) {
        status="Camera: third person needs current-build native validation";
        return false;
    }
    const bool november=build==build_compatibility::novemberUpdateBuild;
    const bool updated=build==14197 || november;
    const uintptr_t overrideRva=november?0xb929b0:
        updated?0xb91f10:build_compatibility::overrideViewOffset;
    const uintptr_t thirdRva=november?0xb59de0:
        updated?0xb59340:build_compatibility::enterThirdPersonOffset;
    const uintptr_t firstRva=november?0xb59d00:
        updated?0xb59260:build_compatibility::enterFirstPersonOffset;
    cameraInputSlot=november?0x2230210:
        updated?0x222e170:build_compatibility::cameraInputSlot;

    const auto target=M::FindPattern("client.dll",
        "4C 8B DC 49 89 4B 08 53 55 56 57 41 54 41 55 41 56 41 57 48 81 EC ? ? ? ? 41 0F 29 73 A8 48 8B F1");
    // This access validates the known OverrideView instruction layout.
    // It is NOT the FOV field and must not be written.
    constexpr unsigned char orthoFieldRef[]={0x4c,0x8d,0xa3,0x98,0x04,0,0};
    if(reinterpret_cast<uintptr_t>(target)!=boundClient+overrideRva ||
       !Matches(boundClient+overrideRva+0xa6,orthoFieldRef)) {
        status="Camera: legacy OverrideView binding did not match";return false;
    }
    constexpr unsigned char thirdEntry[]={0x48,0x83,0xec,0x38,0x48,0x8b,0x0d};
    constexpr unsigned char firstEntry[]={0x48,0x83,0xec,0x28,0x48,0x8b,0x0d};
    const uintptr_t commandSlot=november?0x2552b50:
        updated?0x254f4c0:cameraInputSlot;
    const auto referencesCommandSlot=[&](uintptr_t rva) {
        std::int32_t displacement=0;
        return Read(boundClient+rva+7,displacement) &&
            static_cast<std::intptr_t>(rva+11)+displacement==
                static_cast<std::intptr_t>(commandSlot);
    };
    if(!Matches(boundClient+thirdRva,thirdEntry) ||
       !Matches(boundClient+firstRva,firstEntry) ||
       !referencesCommandSlot(thirdRva) ||
       !referencesCommandSlot(firstRva)) {
        status="Camera: third-person command binding did not match";
        return false;
    }
    enterThird=reinterpret_cast<CameraCommand>(boundClient+thirdRva);
    enterFirst=reinterpret_cast<CameraCommand>(boundClient+firstRva);
    viewHookAddress=target;
    if(MH_CreateHook(target,reinterpret_cast<void*>(OverrideView),
                     reinterpret_cast<void**>(&originalView))!=MH_OK) {
        status="Camera: third-person hook creation failed";return false;
    }
    if(MH_EnableHook(target)!=MH_OK) {
        MH_RemoveHook(target);
        status="Camera: third-person hook activation failed";return false;
    }
    viewInstalled=true;
    return true;
}
} // namespace

inline void SetOptions(bool fov,float degrees,bool third) {
    requestedFov=std::isfinite(degrees)?std::clamp(degrees,20.f,160.f):90.f;
    fovEnabled=fov;
    thirdEnabled=third;
}
inline const char* Status() {return status.load(std::memory_order_relaxed);}

inline void Maintain() {
    if(stopping || (!fovEnabled && !thirdEnabled))return;
    if((!fovEnabled || fovInstalled) && (!thirdEnabled || viewInstalled))return;
    const ULONGLONG now=GetTickCount64();
    if(now<nextCameraAttempt)return;
    nextCameraAttempt=now+5000;

    const auto offsets=runtime_offsets::Current();
    if(!offsets || offsets->client!=reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll")) ||
       !offsets->client || !SupportedBuild(*offsets) ||
       !offsets->OptionalField("C_BaseEntity::m_iHealth") ||
       !offsets->OptionalField("C_CSPlayerPawn::m_bIsScoped") ||
       !offsets->globals.count("dwLocalPlayerPawn")) {
        status="Camera: waiting for supported build and schema";return;
    }
    boundClient=offsets->client;
    boundBuild=offsets->build;
    if(fovEnabled && !fovInstalled)InstallFov();
    if(thirdEnabled && !viewInstalled)InstallThirdPerson(offsets->build);

    if(fovInstalled && viewInstalled)
        status="Camera: FOV and third person ready";
    else if(fovInstalled && thirdEnabled)
        status="Camera: FOV ready; third-person bindings unavailable";
    else if(fovInstalled)
        status="Camera: FOV ready";
    else if(viewInstalled && fovEnabled)
        status="Camera: third person ready; FOV getter not found";
    else if(viewInstalled)
        status="Camera: third person ready";
}

inline bool Stop() {
    stopping=true;
    // Undo any camera transition on the game thread before detaching the hook.
    const ULONGLONG deadline=GetTickCount64()+250;
    while(ownsThird && GetTickCount64()<deadline)Sleep(5);
    std::lock_guard<std::mutex> lock(callbackMutex);
    if(ownsThird)return false;
    const MH_STATUS view=viewInstalled?MH_DisableHook(viewHookAddress):MH_OK;
    const MH_STATUS fov=fovInstalled?MH_DisableHook(fovHookAddress):MH_OK;
    const auto disabled=[](MH_STATUS result) {
        return result==MH_OK || result==MH_ERROR_DISABLED;
    };
    return disabled(view) && disabled(fov);
}
} // namespace camera_runtime
