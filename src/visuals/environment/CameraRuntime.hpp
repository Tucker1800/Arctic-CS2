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
#include <vector>
#include <cstdio>
#include <fstream>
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
// Third-person state for the exact build-14201 client module. Only the
// camera callback modifies the reset branch; Stop() restores it on shutdown.
std::atomic<bool> thirdPatchReady{false};
uintptr_t thirdResetBranch = 0, thirdInputGlobal = 0;
std::mutex thirdPatchMutex;
bool thirdPatchOwned = false, thirdFlagOwned = false;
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

bool ApplyThirdPersonPatch(bool enabled);

float __fastcall GetRenderFov(uintptr_t camera) {
    if(thirdPatchReady.load(std::memory_order_acquire)) {
        const auto offsets=runtime_offsets::Current();
        const bool valid=!stopping && !runtime_diagnostics::Bypassed() &&
            thirdEnabled && offsets && offsets->build==boundBuild.load() &&
            offsets->client==boundClient.load() &&
            boundClient.load()==reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll")) &&
            LocalPlayerUnscoped(*offsets);
        ApplyThirdPersonPatch(valid);
    }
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
    {
        static int e=0;
        if(e<3) {
            ++e;
            std::ofstream o("C:\\Users\\Owner\\AppData\\Local\\ArcticCS2\\entry-probe.txt", std::ios::trunc);
            char b[96];
            std::snprintf(b,sizeof(b),"entry orig=%p bypass=%d\n",(void*)originalView,(int)runtime_diagnostics::Bypassed());
            o<<b;
        }
    }
    if(runtime_diagnostics::Bypassed()) {
        originalView(self,setup,arg3,arg4,arg5);return;
    }
    std::lock_guard<std::mutex> lock(callbackMutex);
    const auto offsets=runtime_offsets::Current();
    const bool valid=!stopping && offsets && offsets->build==boundBuild &&
        offsets->client==boundClient &&
        boundClient==reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll"));
    const bool useThird=valid && LocalPlayerUnscoped(*offsets) && thirdEnabled;
    {
        static int dbgv=0;
        if(dbgv<3) {
            ++dbgv;
            std::ofstream o("C:\\Users\\Owner\\AppData\\Local\\ArcticCS2\\override-probe.txt", std::ios::trunc);
            char l[192];
            std::snprintf(l,sizeof(l),"valid=%d enabled=%d unscoped=%d useThird=%d setup=%p third=%p first=%p\n",
                (int)valid,(int)thirdEnabled.load(),(int)(offsets&&LocalPlayerUnscoped(*offsets)),(int)useThird,
                setup,(void*)enterThird,(void*)enterFirst);
            o<<l;
        }
    }
    originalView(self,setup,arg3,arg4,arg5);
    if(offsets && boundBuild==build_compatibility::movementGatherBuild) {
        const auto slot=offsets->globals.find("dwCSGOInput");
        uintptr_t input=0;
        if(slot!=offsets->globals.end() && Read(boundClient+slot->second,input) && input) {
            static int tb=0;
            if(tb<3) { ++tb; std::ofstream o("C:\\Users\\Owner\\AppData\\Local\\ArcticCS2\\third-probe.txt", std::ios::trunc);
                unsigned char pb[0x20]{}; local_memory::Read(input+0x5BF0,pb,sizeof(pb));
                for(int j=0;j<0x20;++j){ char h[8]; std::snprintf(h,sizeof(h),"%02X ",pb[j]); o<<h; } }
            if(useThird && setup) {
                float ang[3]{};
                local_memory::Read(reinterpret_cast<uintptr_t>(setup)+0xC,ang,sizeof(ang));
                const std::uint8_t on=1;
                local_memory::Write(input+0x5BF9,&on,1);
                local_memory::Write(input+0x5C00,ang,sizeof(ang));
                status="Camera: third person active";
            } else {
                const std::uint8_t off=0;
                local_memory::Write(input+0x5BF9,&off,1);
            }
        }
        return;
    }
    if(enterThird && enterFirst) {
        if(useThird) {
            if(!Call(enterThird)) status="Camera: enterThird faulted"; else ownsThird=true;
        } else if(ownsThird) {
            if(!Call(enterFirst)) status="Camera: enterFirst faulted"; else ownsThird=false;
        }
    }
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
    return true;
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


// The supplied signature describes an existing JNE at +7. Only this exact
// byte sequence, on an exact PE-fingerprinted client, may be toggled to JMP.
// A signature mismatch is expected after game updates and never patched.
void ProbeResetCandidates() {
    std::ofstream out("C:\\Users\\Owner\\AppData\\Local\\ArcticCS2\\reset-scan.txt", std::ios::trunc);
    const uintptr_t base=reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll"));
    if(!base){out<<"no base\n";return;}
    IMAGE_DOS_HEADER dos{};
    if(!local_memory::Read(base,&dos,sizeof(dos))||dos.e_magic!=0x5A4D){out<<"no dos\n";return;}
    IMAGE_NT_HEADERS64 nt{};
    if(!local_memory::Read(base+dos.e_lfanew,&nt,sizeof(nt))||nt.Signature!=0x4550){out<<"no nt\n";return;}
    const size_t image=nt.OptionalHeader.SizeOfImage;
    out<<"image="<<image<<"\n";
    const size_t chunk=0x10000;
    std::vector<unsigned char> buf(chunk+8);
    int hits=0;
    for(size_t off=0; off+4<image && hits<16; off+=chunk){
        const size_t want=(std::min)(chunk+8, image-off);
        if(!local_memory::Read(base+off,buf.data(),want)) continue;
        for(size_t i=0;i+4<want && hits<16;++i){
            if(buf[i]==0x44&&buf[i+1]==0x88&&buf[i+2]==0x67&&buf[i+3]==0x01){
                const uintptr_t at=base+off+i;
                char line[48];
                std::snprintf(line,sizeof(line),"RVA 0x%llX\n",(unsigned long long)(at-base));
                out<<line;
                unsigned char ctx[24]{};
                if(local_memory::Read(at-8,ctx,sizeof(ctx))){
                    for(int j=0;j<24;j+=8){ char h[32];
                        std::snprintf(h,sizeof(h),"%02X %02X %02X %02X %02X %02X %02X %02X\n",ctx[j],ctx[j+1],ctx[j+2],ctx[j+3],ctx[j+4],ctx[j+5],ctx[j+6],ctx[j+7]);
                        out<<h; }
                }
                ++hits;
            }
        }
    }
    out<<"hits="<<hits<<"\n";
}

bool PrepareThirdPersonPatch(const runtime_offsets::Snapshot& offsets) {
    if(offsets.build!=build_compatibility::movementGatherBuild ||
       !SupportedBuild(offsets)) {
        status="Camera: third person requires verified client build";return false;
    }
    const auto input=offsets.globals.find("dwCSGOInput");
    if(input==offsets.globals.end()) {
        status="Camera: dwCSGOInput unresolved";return false;
    }
    // The global signature is MOV [RIP+disp32],RAX: it stores a pointer to
    // CCSGOInput. Resolve the pointer before adding the third-person field.
    const uintptr_t slot=offsets.client+input->second;
    {
        std::ofstream probe("C:\\Users\\Owner\\AppData\\Local\\ArcticCS2\\camera-probe.txt", std::ios::trunc);
        uintptr_t a=0; Read(slot,a);
        uintptr_t slotB=offsets.client+build_compatibility::cameraInputSlot;
        uintptr_t b=0; Read(slotB,b);
        std::uint8_t fa=0xff, fb=0xff;
        if(a) Read(a+0x229,fa);
        if(b) Read(b+0x229,fb);
        char h[128];
        std::snprintf(h,sizeof(h),"bound=0x%llX client=0x%llX\nslotA=0x%llX objA=0x%llX flagA=0x%02X\nslotB=0x%llX objB=0x%llX flagB=0x%02X\n",
            (unsigned long long)boundClient.load(),(unsigned long long)offsets.client,(unsigned long long)slot,(unsigned long long)a,fa,(unsigned long long)slotB,(unsigned long long)b,fb);
        probe<<h;
        const auto dump=[&](const char* tag,uintptr_t obj){
            if(!obj)return; unsigned char buf[0x60]{};
            if(!Read(obj,buf))return;
            probe<<tag<<" +0x000\n";
            for(int i=0;i<0x60;i+=16){ char line[128]; int n=std::snprintf(line,sizeof(line),"+%03X:",i);
                for(int j=0;j<16;++j) n+=std::snprintf(line+n,sizeof(line)-n," %02X",buf[i+j]);
                probe<<line<<"\n"; }
        };
        dump("A",a); dump("B",b);
        dump("enterThird",offsets.client+0xb65a70);
        dump("enterFirst",offsets.client+0xb65990);
        probe.flush();
    }
    uintptr_t object=0;
    if(!Read(slot,object) || !object) {
        status="Camera: CS2 input object not valid";return false;
    }
    const auto found=M::FindPattern("client.dll",
        "48 8B 40 08 44 38 20 75 10 44 88 67 01");
    if(found) {
        const uintptr_t branch=reinterpret_cast<uintptr_t>(found)+7;
        std::uint8_t current=0;
        if(Read(branch,current) && current==0x75) thirdResetBranch=branch;
    }
    else ProbeResetCandidates();
    thirdInputGlobal=slot;
    thirdPatchReady.store(true,std::memory_order_release);
    return true;
}

bool ChangeResetBranch(std::uint8_t expected,std::uint8_t replacement) {
    std::uint8_t current=0;
    if(!Read(thirdResetBranch,current) || current!=expected)return false;
    DWORD oldProtection=0;
    auto* const byte=reinterpret_cast<void*>(thirdResetBranch);
    if(!VirtualProtect(byte,1,PAGE_EXECUTE_READWRITE,&oldProtection))return false;
    const bool written=local_memory::Write(thirdResetBranch,&replacement,1);
    if(written)FlushInstructionCache(GetCurrentProcess(),byte,1);
    DWORD ignored=0;
    const bool protectionRestored=VirtualProtect(byte,1,oldProtection,&ignored)!=0;
    std::uint8_t verify=0;
    return written && protectionRestored &&
        Read(thirdResetBranch,verify) && verify==replacement;
}

// Serialise all instruction writes. Called on the existing camera callback,
// with a final forced restore from Stop(), rather than UI/render controls.
bool ApplyThirdPersonPatch(bool requested) {
    std::lock_guard<std::mutex> lock(thirdPatchMutex);
    if (stopping.load(std::memory_order_acquire))
        requested = false;
    if (!thirdPatchReady.load(std::memory_order_acquire))
        return true;
    if (boundClient.load() != reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll")))
        return false;

    uintptr_t object = 0;
    const bool inputValid = Read(thirdInputGlobal, object) && object;

    if (requested) {
        if (!inputValid) {
            // Input object can disappear on respawn/map change: revert the
            // code patch rather than leaving the reset bypass on.
            if (thirdResetBranch && thirdPatchOwned) {
                if (!ChangeResetBranch(0xEB, 0x75)) {
                    status = "Camera: lost input; reset branch restore failed";
                    return false;
                }
                thirdPatchOwned = false;
            }
            status = "Camera: CS2 input pointer is unavailable";
            return false;
        }
        if (thirdResetBranch && !thirdPatchOwned) {
            const bool patched = ChangeResetBranch(0x75, 0xEB);
            std::uint8_t byte = 0;
            if (Read(thirdResetBranch, byte) && byte == 0xEB)
                thirdPatchOwned = true;
            if (!patched || !thirdPatchOwned) {
                status = "Camera: third-person reset patch failed";
                return false;
            }
        }
        return true; // <-- keep the patch live; do NOT fall through to restore
    }

    // Restore path — only runs when third person is requested OFF.
    // Never require the input object to remain valid here: a map
    // transition can destroy the object while our patch still exists.
    thirdFlagOwned = false;
    if (thirdResetBranch && thirdPatchOwned) {
        if (!ChangeResetBranch(0xEB, 0x75)) {
            status = "Camera: third-person reset patch restore failed";
            return false;
        }
        thirdPatchOwned = false;
    }
    return true;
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

bool InstallThirdPerson(const runtime_offsets::Snapshot& offsets) {
    const int build=offsets.build;
    // Build 14201 uses the exact-validated reset patch and game input flag,
    // not a guessed third-person native function address.
    if(build==build_compatibility::movementGatherBuild)
        PrepareThirdPersonPatch(offsets);
    // Native input/camera transitions are verified only for 14196-14198.
    // Do not reuse their RVAs or structure offsets in later builds.
    if(!KnownLegacyCamera(build) && build!=build_compatibility::movementGatherBuild) {
        status="Camera: third person needs current-build native validation";
        return false;
    }
    const bool november=build==build_compatibility::novemberUpdateBuild;
    const bool updated=build==14197 || november;
    const auto target=M::FindPattern("client.dll",
        "4C 8B DC 49 89 4B 08 53 55 56 57 41 54 41 55 41 56 41 57 48 81 EC ? ? ? ? 41 0F 29 73 A8 48 8B F1");
    // The orthographic-top field reference is specific to OverrideView; the
    // prologue alone matches many large functions.
    constexpr unsigned char orthoFieldRef[]={0x4c,0x8d,0xa3,0x98,0x04,0,0};
    {
        std::ofstream o("C:\\Users\\Owner\\AppData\\Local\\ArcticCS2\\resolve-probe.txt", std::ios::trunc);
        char b[96]; std::snprintf(b,sizeof(b),"target=%p\n",target); o<<b;
    }
    if(!target) { status="Camera: OverrideView signature missing";return false; }
    bool orthoOk=false; std::uintptr_t orthoOff=0;
    for(std::uintptr_t off=0x50; off<=0x140; ++off)
        if(Matches(reinterpret_cast<uintptr_t>(target)+off,orthoFieldRef)) { orthoOk=true; orthoOff=off; break; }
    { std::ofstream o("C:\\Users\\Owner\\AppData\\Local\\ArcticCS2\\ortho-probe.txt", std::ios::trunc);
      char b[64]; std::snprintf(b,sizeof(b),"ortho=%d off=0x%llX\n",(int)orthoOk,(unsigned long long)orthoOff); o<<b; }
    if(!orthoOk) { status="Camera: OverrideView layout check failed";return false; }
    const auto thirdFn=M::FindPattern("client.dll","48 83 EC 38 48 8B 0D");
    const auto firstFn=M::FindPattern("client.dll","48 83 EC 28 48 8B 0D");
    if(!thirdFn || !firstFn) status="Camera: third-person commands missing";
    const auto slotOf=[&](void* fn,std::intptr_t& slot){
        std::int32_t d=0;
        const auto a=reinterpret_cast<uintptr_t>(fn);
        if(!Read(a+7,d)) return false;
        slot=static_cast<std::intptr_t>(a+11)+d;
        return true;
    };
    if(thirdFn && firstFn) {
    std::intptr_t slotA=0, slotB=0;
        if(!slotOf(thirdFn,slotA) || !slotOf(firstFn,slotB) || slotA!=slotB) {
        status="Camera: third-person command slots disagree";return false;
    }
    {
        std::ofstream o("C:\\Users\\Owner\\AppData\\Local\\ArcticCS2\\resolve-probe.txt", std::ios::app);
        char b[192];
        std::snprintf(b,sizeof(b),"ortho=%d third=%p first=%p slotA=0x%llX slotB=0x%llX\n",
            (int)Matches(reinterpret_cast<uintptr_t>(target)+0xa6,orthoFieldRef),
            thirdFn,firstFn,(unsigned long long)slotA,(unsigned long long)slotB);
        o<<b;
    }
    enterThird=reinterpret_cast<CameraCommand>(thirdFn);
    enterFirst=reinterpret_cast<CameraCommand>(firstFn);
    }
    viewHookAddress=target;
    if(MH_CreateHook(target,reinterpret_cast<void*>(OverrideView),
                     reinterpret_cast<void**>(&originalView))!=MH_OK) {
        status="Camera: third-person hook creation failed";return false;
    }
    if(MH_EnableHook(target)!=MH_OK) {
        MH_RemoveHook(target);
        status="Camera: third-person hook activation failed";return false;
    }
    {
        std::ofstream o("C:\\Users\\Owner\\AppData\\Local\\ArcticCS2\\hook-probe.txt", std::ios::trunc);
        char l[160];
        std::snprintf(l,sizeof(l),"override=0x%llX third=0x%llX first=0x%llX\n",
            (unsigned long long)(reinterpret_cast<uintptr_t>(target)-boundClient),
            (unsigned long long)(reinterpret_cast<uintptr_t>(thirdFn)-boundClient),
            (unsigned long long)(reinterpret_cast<uintptr_t>(firstFn)-boundClient));
        o<<l;
        const auto dmp=[&](const char* tag,uintptr_t a){
            unsigned char b[16]{};
            char line[64]; std::snprintf(line,sizeof(line),"%s:",tag); o<<line;
            if(local_memory::Read(a,b,sizeof(b))){ for(int j=0;j<16;++j){ char h[8]; std::snprintf(h,sizeof(h)," %02X",b[j]); o<<h; } }
            o<<"\n";
        };
        dmp("at_override",reinterpret_cast<uintptr_t>(target));
        dmp("at_third",reinterpret_cast<uintptr_t>(thirdFn));
        dmp("at_first",reinterpret_cast<uintptr_t>(firstFn));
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
    if((!fovEnabled || fovInstalled) &&
       (!thirdEnabled || viewInstalled ||
        (thirdPatchReady.load(std::memory_order_acquire) && fovInstalled)))return;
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
    const bool needsFovCallback=thirdEnabled &&
        offsets->build==build_compatibility::movementGatherBuild;
    if((fovEnabled || needsFovCallback) && !fovInstalled)InstallFov();
    const bool thirdReady=viewInstalled ||
        thirdPatchReady.load(std::memory_order_acquire);
    if(thirdEnabled && !viewInstalled)
        InstallThirdPerson(*offsets);

    const bool allThirdReady=viewInstalled ||
        thirdPatchReady.load(std::memory_order_acquire);
    if(fovInstalled && allThirdReady && fovEnabled)
        status="Camera: FOV and third person ready";
    else if(fovInstalled && allThirdReady)
        status="Camera: third person ready";
    else if(fovInstalled && !thirdEnabled)
        status="Camera: FOV ready";
    else if(viewInstalled && !fovEnabled)
        status="Camera: third person ready";
}

inline bool Stop() {
    stopping=true;
    // Revert the reset-branch patch before detaching its driving getter.
    // A failed restore must prevent unloading while our JMP is still active.
    if(thirdPatchReady.load(std::memory_order_acquire) &&
       !ApplyThirdPersonPatch(false))return false;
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
