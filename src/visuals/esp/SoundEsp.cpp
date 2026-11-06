#include "src/visuals/esp/SoundEsp.hpp"
#include "src/memory/LocalMemory.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "src/memory/BuildCompatibility.hpp"
#include "src/runtime/DiagnosticMode.hpp"
#include <atomic>
#include <mutex>
#include <cstring>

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
constexpr EventKey radiusKey{Hash("radius",6),0xffffffffu,"radius"};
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
std::atomic<const char*> status{"Sound ESP: off"};
std::atomic<unsigned long long> receivedEvents{0},decodedEvents{0},createdMarkers{0};
std::mutex lifecycleMutex,queueMutex;
Settings options;
Buffer sounds;

bool Register(void* object,bool add,bool& known) {
    known=true;
    __try {
        auto table=*reinterpret_cast<void***>(object);
        if(add)return reinterpret_cast<AddListener>(table[3])(object,&listener,"player_sound",false);
        reinterpret_cast<RemoveListener>(table[5])(object,&listener);
        return !reinterpret_cast<FindListener>(table[4])(object,&listener,"player_sound");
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
void Listener::FireGameEvent(void* event) {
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
        if(!Audible(eye,position,float(radius)))return;
        std::lock_guard<std::mutex> lock(queueMutex);
        if(!options.enabled||stopping)return;
        const bool enemy=Enemy(localTeam,playerTeam,options.teammatesEnemies);
        if((enemy&&!options.enemies)||(!enemy&&!options.friendly))return;
        sounds.Add({position,GetTickCount64(),enemy});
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
bool NeedsTick(){return wanted||registered;}
void TickGameThread() {
    std::lock_guard<std::mutex> lock(lifecycleMutex);
    if(stopping||!wanted) {
        if(registered) {
            bool known=false;
            if(reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll"))!=clientBase||!Register(manager,false,known)) {
                status="Sound ESP: listener removal failed";return;
            }
            registered=false;
        }
        return;
    }
    if(registered)return;
    const auto now=GetTickCount64();if(now<nextAttempt)return;nextAttempt=now+1000;
    const auto offsets=runtime_offsets::Current();
    if(!offsets||offsets->build!=build_compatibility::schemaLayoutBuild) {
        status="Sound ESP: unsupported event ABI/build";return;
    }
    const auto client=GetModuleHandleW(L"client.dll");
    if(reinterpret_cast<uintptr_t>(client)!=offsets->client)return;
    using Factory=void*(__cdecl*)(const char*,int*);
    const auto factory=reinterpret_cast<Factory>(GetProcAddress(client,"CreateInterface"));
    if(!factory){status="Sound ESP: event interface unavailable";return;}
    manager=factory("GAMEEVENTSMANAGER002",nullptr);
    if(!manager){status="Sound ESP: event interface unavailable";return;}
    clientBase=offsets->client;
    bool known=false;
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
