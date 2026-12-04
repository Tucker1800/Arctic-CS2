extern "C" void ArcticRegisterHook(void* target, void* trampoline); // shim registry
extern "C" void ArcticRegisterHook(void* target, void* trampoline); // shim registry
#include "src/runtime/ModuleNames.h"
#include "src/misc/AutoAccept.hpp"
#include "src/misc/AutoAcceptCore.hpp"
#include "src/memory/BuildCompatibility.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "src/memory/LocalMemory.hpp"
#include "src/runtime/DiagnosticMode.hpp"
#include "third_party/lootline/ArcticLootlineAdapter.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <atomic>
#include <mutex>

extern std::atomic<bool> gArcticStopRequested;
namespace auto_accept {
namespace {
using SoundEvent=__int64(__fastcall*)(void*,const char*,void*,float);
using SetReady=bool(__fastcall*)(void*,const char*);
SoundEvent original=nullptr;
SetReady ready=nullptr;
void* hookAddress=nullptr;
uintptr_t boundClient=0,attemptedClient=0;
bool installed=false;
std::atomic<bool> requested{false},stopping{false};
std::atomic<unsigned> generation{0};
std::atomic<const char*> status{"Auto-accept: off"};
std::atomic<const char*> bindingStatus{"Auto-accept: waiting for verified binding"};
std::mutex eventMutex;
Gate gate;

bool ReadEvent(const char* source,char(&out)[64]) {
    if(!source)return false;
    for(unsigned i=0;i<sizeof(out)-1;++i) {
        if(!local_memory::Read(reinterpret_cast<uintptr_t>(source+i),out+i,1))return false;
        if(!out[i])return true;
    }
    return false;
}
bool Accept() {
    __try {return ready && ready(nullptr,"accept");}
    __except(local_memory::Filter(GetExceptionCode())) {return false;}
}
__int64 __fastcall OnSoundEvent(void* context,const char* name,void* argument,float volume) {
    // Preserve every argument and the forwarding result. Accept only from this
    // existing UI callback; no detached workers, Sleep or scheduled DLL calls.
    const auto result=original(context,name,argument,volume);
    unsigned epoch=0;
    {
        std::lock_guard<std::mutex> lock(eventMutex);
        if(!requested || stopping || gArcticStopRequested || runtime_diagnostics::Bypassed()) {
            gate.Reset();return result;
        }
        char event[64]{};
        if(!ReadEvent(name,event) || !gate.Event(event,GetTickCount64()))return result;
        epoch=generation.load();
    }
    // Never hold our lock across a game call: it can dispatch another sound.
    if(!requested || stopping || gArcticStopRequested || runtime_diagnostics::Bypassed() || generation!=epoch)return result;
    if(reinterpret_cast<uintptr_t>(GetModuleHandleW(arctic::names::ClientDll()))!=boundClient) {
        status="Auto-accept: client changed; restart required";return result;
    }
    const bool accepted=Accept();
    {
        std::lock_guard<std::mutex> lock(eventMutex);
        if(generation==epoch) {
            gate.Complete(accepted);
            status=accepted?"Auto-accept: acceptance requested":"Auto-accept: request failed (bounded retry)";
        }
    }
    return result;
}
}
void Configure(bool enabled) {
    if(stopping)return;
    if(requested.exchange(enabled)!=enabled) {
        std::lock_guard<std::mutex> lock(eventMutex);++generation;gate.Reset();
        status=enabled?bindingStatus.load():"Auto-accept: off";
    }
}
void Maintain() {
    if(stopping || !requested || runtime_diagnostics::Bypassed())return;
    if(installed)return;
    const auto offsets=runtime_offsets::Current();
    if(!offsets || !offsets->client)return;
    if(offsets->build!=build_compatibility::schemaLayoutBuild) {
        bindingStatus="Auto-accept: unsupported client build";status=bindingStatus.load();return;
    }
    if(attemptedClient==offsets->client)return;
    attemptedClient=offsets->client;
    // Cross-checked offline against the installed build 14196, including the
    // SetLocalPlayerReady registration and the specific popup sound path.
    const auto acceptAddress=M::FindPattern("client.dll",
        "40 53 48 83 EC 20 48 8B DA 48 8D 15 ? ? ? ? 48 8B CB FF 15 ? ? ? ? 85 C0 75 14 BA 02 00");
    const auto eventAddress=M::FindPattern("client.dll",
        "40 56 57 41 57 48 83 EC 40 48 8B 3D ? ? ? ? 4D 85 C0 48 8B 35 ? ? ? ? 4C 8B FA 49 0F 45 F8");
    if(reinterpret_cast<uintptr_t>(acceptAddress)!=offsets->client+0xff8cd0 ||
        reinterpret_cast<uintptr_t>(eventAddress)!=offsets->client+0xd5b970) {
        bindingStatus="Auto-accept: binding mismatch; disabled";status=bindingStatus.load();return;
    }
    ready=reinterpret_cast<SetReady>(acceptAddress);boundClient=offsets->client;hookAddress=eventAddress;
    ArcticRegisterHook(hookAddress, reinterpret_cast<void*>(original));
    if(MH_CreateHook(hookAddress,reinterpret_cast<void*>(OnSoundEvent),reinterpret_cast<void**>(&original))!=MH_OK) {
        bindingStatus="Auto-accept: hook creation failed";status=bindingStatus.load();return;
    }
    ArcticRegisterHook(hookAddress, reinterpret_cast<void*>(original));
    if(MH_EnableHook(hookAddress)!=MH_OK) {
        // Leave original/trampoline intact, even on a partially failed enable.
        installed=true;bindingStatus="Auto-accept: hook activation failed";status=bindingStatus.load();return;
    }
    installed=true;bindingStatus="Auto-accept: ready (waits for confirmation beep)";status=bindingStatus.load();
}
bool Stop() {
    stopping=true;requested=false;++generation;
    const auto result=installed?MH_DisableHook(hookAddress):MH_OK;
    {std::lock_guard<std::mutex> lock(eventMutex);gate.Reset();}
    status="Auto-accept: stopped";
    return result==MH_OK || result==MH_ERROR_DISABLED;
}
const char* Status() {return status.load();}
}
