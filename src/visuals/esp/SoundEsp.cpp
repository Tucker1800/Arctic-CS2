#include "src/runtime/ModuleNames.h"
#include "src/visuals/esp/SoundEsp.hpp"
#include "src/visuals/esp/Occlusion.hpp"
#include "src/memory/LocalMemory.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "src/memory/BuildCompatibility.hpp"
#include "src/runtime/DiagnosticMode.hpp"
#include <atomic>
#include <algorithm>
#include <mutex>
#include <cstring>
#include <limits>

namespace sound_esp {
namespace {
// CKV3MemberName and the GAMEEVENTSMANAGER002 ABI from the CS2 public SDK.
// Keep the symbol ID separate from its hash; a string pointer alone is invalid.
struct EventKey {std::uint32_t hash,symbol;const char* text;};
static_assert(sizeof(EventKey)==16);
constexpr std::uint32_t Hash(const char* text,unsigned n) {
    constexpr std::uint32_t m=0x5bd1e995;
    std::uint32_t h=0x31415926^n;unsigned at=0;
    while(n>=4) {
        std::uint32_t k=std::uint8_t(text[at])|(std::uint32_t(std::uint8_t(text[at+1]))<<8)|
            (std::uint32_t(std::uint8_t(text[at+2]))<<16)|(std::uint32_t(std::uint8_t(text[at+3]))<<24);
        k*=m;k^=k>>24;k*=m;h=h*m^k;at+=4;n-=4;
    }
    if(n==3)h^=std::uint32_t(std::uint8_t(text[at+2]))<<16;
    if(n>=2)h^=std::uint32_t(std::uint8_t(text[at+1]))<<8;
    if(n>=1){h^=std::uint8_t(text[at]);h*=m;}
    h^=h>>13;h*=m;h^=h>>15;return h;
}
constexpr EventKey userKey{Hash("userid",6),0xffffffffu,"userid"};
constexpr EventKey attackerKey{Hash("attacker",8),0xffffffffu,"attacker"};
constexpr EventKey radiusKey{Hash("radius",6),0xffffffffu,"radius"};
constexpr EventKey xKey{Hash("x",1),0xffffffffu,"x"};
constexpr EventKey yKey{Hash("y",1),0xffffffffu,"y"};
constexpr EventKey zKey{Hash("z",1),0xffffffffu,"z"};
constexpr EventKey entityKey{Hash("entityid",8),0xffffffffu,"entityid"};
struct Listener {
    virtual ~Listener()=default;
    virtual void FireGameEvent(void* event);
};
Listener listener;
using AddListener=bool(__fastcall*)(void*,Listener*,const char*,bool);
using FindListener=bool(__fastcall*)(void*,Listener*,const char*);
using RemoveListener=void(__fastcall*)(void*,Listener*);
void* manager=nullptr;
uintptr_t clientBase=0;
ULONGLONG nextAttempt=0;
std::atomic<bool> stopping{false},registered{false},wanted{false};
std::atomic<bool> hitWanted{false}, hitReady{false};
std::atomic<unsigned long long> hitCount{0};
std::atomic<const char*> status{"Sound ESP: off"};
std::atomic<unsigned long long> receivedEvents{0},decodedEvents{0},createdMarkers{0};
std::mutex lifecycleMutex,queueMutex;
Settings options;
Buffer sounds;
std::atomic<bool> smokeWanted{false};
std::vector<SmokeDetonation> smokes;

bool Register(void* object,bool add,bool& known) {
    known=true;
    __try {
        auto table=*reinterpret_cast<void***>(object);
        if(add) {
            bool added=false;
            if (wanted) added=reinterpret_cast<AddListener>(table[3])(object,&listener,"player_sound",false);
            if (hitWanted) hitReady=reinterpret_cast<AddListener>(table[3])(object,&listener,"player_hurt",false);
            if (smokeWanted) {
                const auto addListener=reinterpret_cast<AddListener>(table[3]);
                added = addListener(object,&listener,"smokegrenade_detonate",false) || added;
                added = addListener(object,&listener,"smokegrenade_expired",false) || added;
                added = addListener(object,&listener,"round_start",false) || added;
            }
            return added || hitReady;
        }
        reinterpret_cast<RemoveListener>(table[5])(object,&listener);
        const auto find=reinterpret_cast<FindListener>(table[4]);
        return !find(object,&listener,"player_sound") && !find(object,&listener,"player_hurt") &&
            !find(object,&listener,"smokegrenade_detonate") && !find(object,&listener,"smokegrenade_expired") &&
            !find(object,&listener,"round_start");
    } __except(local_memory::Filter(GetExceptionCode())) {known=false;return false;}
}
bool Decode(void* event,uintptr_t& pawn,int& radius) {
    __try {
        auto table=*reinterpret_cast<void***>(event);
        using Name=const char*(__fastcall*)(void*);
        const auto name=reinterpret_cast<Name>(table[1])(event);
        if(!name||std::strcmp(name,"player_sound"))return false;
        using GetInt=int(__fastcall*)(void*,const EventKey&,int);
        using GetPawn=void*(__fastcall*)(void*,const EventKey&);
        radius=reinterpret_cast<GetInt>(table[7])(event,radiusKey,0);
        pawn=reinterpret_cast<uintptr_t>(reinterpret_cast<GetPawn>(table[17])(event,userKey));
        return pawn&&radius>0&&radius<=32768;
    } __except(local_memory::Filter(GetExceptionCode())) {return false;}
}
bool LocalHit(void* event, uintptr_t local) {
    __try {
        auto table=*reinterpret_cast<void***>(event);
        using Name=const char*(__fastcall*)(void*);
        const auto name=reinterpret_cast<Name>(table[1])(event);
        if (!name || std::strcmp(name,"player_hurt")) return false;
        using GetPawn=void*(__fastcall*)(void*,const EventKey&);
        const auto getPawn=reinterpret_cast<GetPawn>(table[17]);
        return reinterpret_cast<uintptr_t>(getPawn(event,attackerKey)) == local &&
            getPawn(event,userKey) && reinterpret_cast<uintptr_t>(getPawn(event,userKey)) != local;
    } __except(local_memory::Filter(GetExceptionCode())) {return false;}
}
enum class SmokeEvent { None, Start, Expire, Clear };
SmokeEvent DecodeSmoke(void* event, SmokeDetonation& smoke) {
    __try {
        auto table=*reinterpret_cast<void***>(event);
        using Name=const char*(__fastcall*)(void*);
        const auto name=reinterpret_cast<Name>(table[1])(event);
        if (!name) return SmokeEvent::None;
        if (!std::strcmp(name,"round_start")) return SmokeEvent::Clear;
        const bool starts=!std::strcmp(name,"smokegrenade_detonate");
        if (!starts && std::strcmp(name,"smokegrenade_expired")) return SmokeEvent::None;
        using GetInt=int(__fastcall*)(void*,const EventKey&,int);
        smoke.entity=reinterpret_cast<GetInt>(table[7])(event,entityKey,-1);
        if (smoke.entity<=0) return SmokeEvent::None;
        if (!starts) return SmokeEvent::Expire;
        using GetFloat=float(__fastcall*)(void*,const EventKey&,float);
        const auto get=reinterpret_cast<GetFloat>(table[9]);
        const auto missing=std::numeric_limits<float>::quiet_NaN();
        smoke.position={get(event,xKey,missing), get(event,yKey,missing), get(event,zKey,missing)};
        return Finite(smoke.position) ? SmokeEvent::Start : SmokeEvent::None;
    } __except(local_memory::Filter(GetExceptionCode())) {return SmokeEvent::None;}
}
void Listener::FireGameEvent(void* event) {
    if (!event || stopping || runtime_diagnostics::Bypassed()) return;
    if (smokeWanted) {
        SmokeDetonation smoke{};
        const auto action=DecodeSmoke(event,smoke);
        if (action!=SmokeEvent::None) {
            std::lock_guard<std::mutex> lock(queueMutex);
            if (!smokeWanted || stopping) return;
            if (action==SmokeEvent::Clear) smokes.clear();
            else {
                smokes.erase(std::remove_if(smokes.begin(),smokes.end(),[&](const auto& old) {
                    return old.entity==smoke.entity;
                }),smokes.end());
                if (action==SmokeEvent::Start) {
                    smoke.started=GetTickCount64();
                    if (smokes.size()>=32) smokes.erase(smokes.begin());
                    smokes.push_back(smoke);
                }
            }
        }
    }
    if (hitWanted && hitReady) {
        const auto offsets=runtime_offsets::Current();
        const auto global=offsets ? offsets->Global("dwLocalPlayerPawn") : 0;
        uintptr_t local=0;
        if (global && offsets->client==clientBase &&
            local_memory::Read(clientBase+global,&local,sizeof(local)) && local && LocalHit(event,local))
            hitCount.fetch_add(1,std::memory_order_relaxed);
    }
    if(stopping||!wanted||runtime_diagnostics::Bypassed())return;
    receivedEvents.fetch_add(1,std::memory_order_relaxed);
    try {
        uintptr_t pawn=0;int radius=0;
        if(!Decode(event,pawn,radius))return;
        decodedEvents.fetch_add(1,std::memory_order_relaxed);
        const auto offsets=runtime_offsets::Current();
        if(!offsets||offsets->client!=clientBase)return;
        const auto scene=offsets->OptionalField("C_BaseEntity::m_pGameSceneNode");
        const auto origin=offsets->OptionalField("CGameSceneNode::m_vecAbsOrigin");
        const auto team=offsets->OptionalField("C_BaseEntity::m_iTeamNum");
        const auto view=offsets->OptionalField("C_BaseModelEntity::m_vecViewOffset");
        const auto localGlobal=offsets->Global("dwLocalPlayerPawn");
        uintptr_t local=0,localNode=0,node=0;std::uint8_t localTeam=0,playerTeam=0;
        Position eye{},position{},viewOffset{};
        auto read=[](uintptr_t at,auto& value){return at&&local_memory::Read(at,&value,sizeof(value));};
        if(!scene||!origin||!team||!view||!localGlobal||!read(clientBase+localGlobal,local)||!local||local==pawn||
            !read(local+scene,localNode)||!localNode||!read(pawn+scene,node)||!node||
            !read(localNode+origin,eye)||!read(node+origin,position)||!read(local+view,viewOffset)||!Finite(viewOffset)||
            !read(local+team,localTeam)||!read(pawn+team,playerTeam)||
            localTeam<2||localTeam>3||playerTeam<2||playerTeam>3)return;
        eye.x+=viewOffset.x;eye.y+=viewOffset.y;eye.z+=viewOffset.z;
        float distance=0.f;
        if(!Audible(eye,position,float(radius),distance))return;
        if(distance>4000.f)return;
        std::lock_guard<std::mutex> lock(queueMutex);
        if(!options.enabled||stopping)return;
        const bool enemy=Enemy(localTeam,playerTeam,options.teammatesEnemies);
        if((enemy&&!options.enemies)||(!enemy&&!options.friendly))return;
        const bool blocked = !occlusion::Visible(aim_core::Vec3{eye.x,eye.y,eye.z}, aim_core::Vec3{position.x,position.y,position.z}, pawn);
        sounds.Add({position,GetTickCount64(),enemy,distance,blocked});
        createdMarkers.fetch_add(1,std::memory_order_relaxed);
    }catch(...) {status="Sound ESP: event skipped";}
}
}
void Configure(Settings settings) {
    std::lock_guard<std::mutex> lock(queueMutex);
    if(options.teammatesEnemies!=settings.teammatesEnemies)sounds.Clear();
    options=settings;
    const bool wasWanted=wanted.exchange(settings.enabled&&(settings.enemies||settings.friendly)&&!stopping);
    if(wanted&&!wasWanted)status="Sound ESP: waiting for game-thread listener";
    if(!wanted){sounds.Clear();if(!stopping)status="Sound ESP: off (enable a sound filter)";}
}
void ConfigureHitEvents(bool enabled) { hitWanted=enabled && !stopping; }
bool HitEventsReady() { return hitReady; }
unsigned long long HitCount() { return hitCount.load(std::memory_order_relaxed); }
void ConfigureSmokeEvents(bool enabled) {
    if (smokeWanted.exchange(enabled && !stopping) && !smokeWanted) {
        std::lock_guard<std::mutex> lock(queueMutex);
        smokes.clear();
    }
}
std::vector<SmokeDetonation> ActiveSmokeDetonations(std::uint64_t now) {
    std::lock_guard<std::mutex> lock(queueMutex);
    smokes.erase(std::remove_if(smokes.begin(),smokes.end(),[now](const auto& smoke) {
        return now>=smoke.started && now-smoke.started>=18000;
    }),smokes.end());
    return smokes;
}
bool NeedsTick(){return wanted||hitWanted||smokeWanted||registered;}
void TickGameThread() {
    std::lock_guard<std::mutex> lock(lifecycleMutex);
    const bool active=wanted||hitWanted||smokeWanted;
    static bool registeredForSound=false, registeredForHits=false, registeredForSmoke=false;
    if (registered && (stopping || !active || registeredForSound!=wanted || registeredForHits!=hitWanted || registeredForSmoke!=smokeWanted)) {
        hitReady=false;
        if(registered) {
            bool known=false;
            if(reinterpret_cast<uintptr_t>(GetModuleHandleW(arctic::names::ClientDll()))!=clientBase||!Register(manager,false,known)) {
                status="Sound ESP: listener removal failed";return;
            }
            registered=false;
        }
    }
    if(stopping || !active || registered)return;
    const auto now=GetTickCount64();if(now<nextAttempt)return;nextAttempt=now+1000;
    const auto offsets=runtime_offsets::Current();
    if(!offsets||!build_compatibility::FrameStageOffset(offsets->build)) {
        status="Sound ESP: unsupported event ABI/build";return;
    }
    const auto client=GetModuleHandleW(arctic::names::ClientDll());
    if(reinterpret_cast<uintptr_t>(client)!=offsets->client)return;
    using Factory=void*(__cdecl*)(const char*,int*);
    const auto factory=reinterpret_cast<Factory>(GetProcAddress(client,"CreateInterface"));
    if(!factory){status="Sound ESP: event interface unavailable";return;}
    manager=factory("GAMEEVENTSMANAGER002",nullptr);
    if(!manager){status="Sound ESP: event interface unavailable";return;}
    clientBase=offsets->client;
    bool known=false;
    registeredForSound=wanted;
    registeredForHits=hitWanted;
    registeredForSmoke=smokeWanted;
    const bool added=Register(manager,true,known);
    registered=added||!known; // A fault may have retained our pointer; do not unload on uncertainty.
    status=added?"Sound ESP: listening for player_sound":"Sound ESP: event listener unavailable or registration uncertain";
}
bool Stop() {
    {std::lock_guard<std::mutex> lock(lifecycleMutex);stopping=true;wanted=false;}
    {std::lock_guard<std::mutex> lock(queueMutex);sounds.Clear();options.enabled=false;}
    const auto until=GetTickCount64()+3000;
    while(registered&&GetTickCount64()<until)Sleep(5);
    return !registered;
}
const char* Status(){return status.load();}
Diagnostics Counters() {
    return {receivedEvents.load(std::memory_order_relaxed),decodedEvents.load(std::memory_order_relaxed),
        createdMarkers.load(std::memory_order_relaxed)};
}
Buffer Snapshot(std::uint64_t now,Settings& settings) {
    std::lock_guard<std::mutex> lock(queueMutex);
    settings=options;
    if(!wanted||stopping||runtime_diagnostics::Bypassed())sounds.Clear();
    sounds.Prune(now);return sounds;
}
}
