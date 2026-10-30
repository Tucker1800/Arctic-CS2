#include "SkinRuntime.hpp"
#include "LocalMemory.hpp"
#include "AppConfig.hpp"
#include "third_party/lootline/ArcticLootlineAdapter.hpp"
#include "third_party/lootline/game_inventory.h"
#include "third_party/minhook/include/MinHook.h"
#include <atomic>
#include <deque>
#include <map>
#include <mutex>
#include <fstream>
#include <iomanip>
#include <algorithm>
#include <cmath>

namespace {
using FrameFn=void(__fastcall*)(void*,int);
using BuildFn=void(__fastcall*)(void*,void*,std::int64_t,int,char,char,void*);
FrameFn original=nullptr;
using EquipFn=bool(__fastcall*)(void*,const char*,const char*,const char*);
EquipFn originalEquip=nullptr;
void* equipAddress=nullptr;
bool equipHookInstalled=false;
struct EquipEvent {int team;std::uint64_t id;std::string slot;};
std::deque<EquipEvent> equipEvents;
std::map<std::pair<int,std::string>,std::uint64_t> equippedSlots;
BuildFn buildSkin=nullptr;
void* frameAddress=nullptr;
std::mutex mutex;
std::deque<skin_runtime::ItemRequest> pending;
std::string status="Select a finish, then add it to your local inventory.";
bool installed=false,attempted=false,inventoryInitialized=false,inventoryLoaded=false;
ULONGLONG inventoryRetryAt=0;
std::atomic<bool> stopping{false},cleaned{false};
struct LocalItem {GameInv::NewItem data;int team=2;bool equip=false;};
std::map<std::uint64_t,LocalItem> localItems; // Accessed only on the game thread.
struct WeaponBackup {uintptr_t item=0;std::uint16_t definition=0;std::uint64_t id=0,applied=0;std::uint32_t account=0,high=0,low=0;};
std::map<uintptr_t,WeaponBackup> backups;
constexpr std::uint64_t IdBase=0x0000710000000000ull;
std::uint64_t nextId=IdBase;

template<class T> bool Read(uintptr_t at,T& value){return local_memory::Read(at,&value,sizeof(value));}
template<class T> bool Write(uintptr_t at,const T& value){return local_memory::Write(at,&value,sizeof(value));}
void SetStatus(std::string text){std::lock_guard<std::mutex> lock(mutex);status=std::move(text);}

std::uint16_t Definition(std::string id) {
    if(id.rfind("weapon_",0)==0)id.erase(0,7);
    if(id=="sfui_wpnhud_knifebayonet")id="bayonet";
    static const std::map<std::string,std::uint16_t> ids{
        {"deagle",1},{"elite",2},{"fiveseven",3},{"glock",4},{"ak47",7},{"aug",8},{"awp",9},
        {"famas",10},{"g3sg1",11},{"galilar",13},{"m249",14},{"m4a1",16},{"mac10",17},{"p90",19},
        {"mp5sd",23},{"ump45",24},{"xm1014",25},{"bizon",26},{"mag7",27},{"negev",28},{"sawedoff",29},
        {"tec9",30},{"taser",31},{"hkp2000",32},{"mp7",33},{"mp9",34},{"nova",35},{"p250",36},
        {"scar20",38},{"sg556",39},{"ssg08",40},{"knife",42},{"knife_t",59},{"m4a1_silencer",60},
        {"usp_silencer",61},{"cz75a",63},{"revolver",64},{"bayonet",500},{"knife_css",503},
        {"knife_flip",505},{"knife_gut",506},{"knife_karambit",507},{"knife_m9_bayonet",508},
        {"knife_tactical",509},{"knife_falchion",512},{"knife_survival_bowie",514},{"knife_butterfly",515},
        {"knife_push",516},{"knife_cord",517},{"knife_canis",518},{"knife_ursus",519},{"knife_gypsy_jackknife",520},
        {"knife_outdoor",521},{"knife_stiletto",522},{"knife_widowmaker",523},{"knife_skeleton",525},
        {"knife_kukri",526},{"studded_bloodhound_gloves",5027},{"t_gloves",5028},{"ct_gloves",5029},
        {"sporty_gloves",5030},{"slick_gloves",5031},{"leather_handwraps",5032},{"motorcycle_gloves",5033},
        {"specialist_gloves",5034},{"studded_hydra_gloves",5035}};
    auto found=ids.find(id);return found==ids.end()?0:found->second;
}
bool CallCreate(const GameInv::NewItem* item) {
    __try {return GameInv::CreateItem(*item);}
    __except(local_memory::Filter(GetExceptionCode())) {return false;}
}
bool CallBuild(uintptr_t item,uintptr_t model) {
    __try {buildSkin(reinterpret_cast<void*>(item),reinterpret_cast<void*>(model),0,2048,0,0,nullptr);return true;}
    __except(local_memory::Filter(GetExceptionCode())) {return false;}
}
uintptr_t Resolve(uintptr_t list,std::uint32_t handle) {
    if(!list || !handle || handle==0xffffffffu)return 0;
    uintptr_t chunk=0,entity=0;const unsigned index=handle&0x7fff;
    if(Read(list+16+8*(index>>9),chunk) && chunk)Read(chunk+112*(index&511),entity);
    return entity;
}
bool Supported() {
    const auto engine=reinterpret_cast<uintptr_t>(GetModuleHandleW(L"engine2.dll"));
    int build=0;return engine && Read(engine+7053352,build) && (build==14193 || build==14194);
}
void Save() {
    try {
        std::filesystem::create_directories(ConfigDirectory());
        std::ofstream file(ConfigDirectory()/"local-inventory.txt",std::ios::trunc);
        file<<"ARCTIC_LOCAL_INVENTORY_1\n";
        for(const auto& [id,item]:localItems) {
            const auto& d=item.data;
            file<<id<<' '<<d.definition<<' '<<d.paintKit<<' '<<d.seed<<' '<<d.wear<<' '<<d.statTrak<<' '
                <<d.quality<<' '<<d.rarity<<' '<<item.team<<' '<<item.equip<<' '<<std::quoted(d.customName)<<'\n';
        }
    } catch(...) {SetStatus("Local item created, but the inventory file could not be saved.");}
}
void LoadSaved() {
    inventoryLoaded=true;
    std::ifstream file(ConfigDirectory()/"local-inventory.txt");std::string header;
    if(!std::getline(file,header) || header!="ARCTIC_LOCAL_INVENTORY_1")return;
    for(int count=0;count<4096;++count) {
        LocalItem item;auto& d=item.data;unsigned definition=0;
        if(!(file>>d.id>>definition>>d.paintKit>>d.seed>>d.wear>>d.statTrak>>d.quality>>d.rarity>>item.team>>item.equip>>std::quoted(d.customName)))break;
        if(d.id<=IdBase || d.id>=IdBase+0x100000000ull || !definition || definition>65535 ||
           d.paintKit<0 || d.paintKit>100000 || d.seed<0 || d.seed>1000 ||
           !std::isfinite(d.wear) || d.wear<0 || d.wear>1 || d.customName.size()>31 || (item.team!=2 && item.team!=3))continue;
        d.definition=static_cast<std::uint16_t>(definition);nextId=std::max(nextId,d.id);
        if(!GameInv::HasItem(d.id) && CallCreate(&d)) {
            localItems[d.id]=item;
            if(item.equip) {
                const auto slot=GameInv::DefaultSlot(d.id);
                if(slot.empty() || !GameInv::LoadoutEquip(item.team==3?"ct":"t",d.id,slot.c_str()))localItems[d.id].equip=false;
            }
        }
    }
}
void RestoreWeapon(uintptr_t weapon,const WeaponBackup& saved) {
    std::uint64_t current=0;std::uint16_t definition=0;
    if(!Read(saved.item+442,definition) || definition!=saved.definition ||
       !Read(saved.item+456,current) || current!=saved.applied)return;
    Write(saved.item+456,saved.id);Write(saved.item+464,saved.high);Write(saved.item+468,saved.low);Write(saved.item+472,saved.account);
    if(buildSkin)CallBuild(saved.item,weapon);
}
void CleanupGame() {
    for(const auto& [weapon,saved]:backups)RestoreWeapon(weapon,saved);
    backups.clear();
    for(const auto& [id,item]:localItems)GameInv::RemoveItem(id);
    localItems.clear();cleaned=true;
}
void ApplyOwnedWeapons() {
    if(!buildSkin)return;
    const auto client=reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll"));
    uintptr_t pawn=0,list=0,services=0,data=0;int team=0,count=0;
    std::uint8_t teamByte=0;
    if(!Read(client+39229640,pawn) || !pawn || !Read(pawn+999,teamByte) ||
       !Read(client+([]{const auto e=reinterpret_cast<uintptr_t>(GetModuleHandleW(L"engine2.dll"));int b=0;Read(e+7053352,b);return b==14194?41020200:41020168;}()),list) || !list || !Read(pawn+4848,services) || !services ||
       !Read(services+72,count) || count<0 || count>64 || !Read(services+80,data) || !data)return;
    team=teamByte;
    for(int i=0;i<count;++i) {
        std::uint32_t handle=0;if(!Read(data+4*i,handle))continue;
        const uintptr_t weapon=Resolve(list,handle),item=weapon+4752+80;
        std::uint16_t definition=0;if(!weapon || !Read(item+442,definition))continue;
        const LocalItem* chosen=nullptr;
        for(const auto& entry:localItems)if(entry.second.equip && entry.second.team==team && entry.second.data.definition==definition)chosen=&entry.second;
        if(!chosen) {
            if(auto prior=backups.find(weapon);prior!=backups.end()) {RestoreWeapon(weapon,prior->second);backups.erase(prior);}
            continue;
        }
        std::uint64_t id=0;if(!Read(item+456,id) || id==chosen->data.id)continue;
        WeaponBackup saved; saved.item=item;saved.definition=definition;saved.id=id;saved.applied=chosen->data.id;
        if(!Read(item+472,saved.account) || !Read(item+464,saved.high) || !Read(item+468,saved.low))continue;
        if(auto prior=backups.find(weapon);prior!=backups.end() && prior->second.item==item && prior->second.definition==definition && prior->second.applied==id) {
            saved.id=prior->second.id;saved.account=prior->second.account;saved.high=prior->second.high;saved.low=prior->second.low;
        }
        backups[weapon]=saved;
        if(!Write(item+456,chosen->data.id) || !Write(item+464,std::uint32_t(chosen->data.id>>32)) ||
           !Write(item+468,std::uint32_t(chosen->data.id)) || !Write(item+472,GameInv::AccountId()))continue;
        CallBuild(item,weapon);
        std::uint32_t hudHandle=0;
        if(Read(weapon+6360,hudHandle))if(const auto hud=Resolve(list,hudHandle))CallBuild(item,hud);
    }
}
void Tick() {
    if(stopping) {CleanupGame();return;}
    if(!Supported()) {SetStatus("Skins: unsupported game build; no items applied.");return;}
    if(!inventoryInitialized) {
        const auto now=GetTickCount64();if(now<inventoryRetryAt)return;inventoryRetryAt=now+3000;
        if(!GameInv::Initialize()) {SetStatus(std::string("Inventory unavailable: ")+GameInv::LastError());return;}
        inventoryInitialized=true;
    }
    if(!GameInv::InventoryReady()) {SetStatus("Waiting for CS2's local inventory.");return;}
    if(!inventoryLoaded)LoadSaved();
    std::deque<skin_runtime::ItemRequest> requests;
    {std::lock_guard<std::mutex> lock(mutex);requests.swap(pending);}
    for(const auto& request:requests) {
        const auto definition=Definition(request.weaponId);
        if(!definition) {SetStatus("This catalogue item does not yet have a verified item definition.");continue;}
        LocalItem item;do {item.data.id=++nextId;}while(GameInv::HasItem(item.data.id));item.data.definition=definition;item.data.paintKit=request.paintKit;
        item.data.seed=std::clamp(request.seed,0,1000);item.data.wear=std::clamp(request.wear,0.f,1.f);
        item.data.statTrak=request.statTrak;item.data.quality=request.statTrak?9:definition>=500?3:4;
        item.data.rarity=std::clamp(request.rarity,1,6);item.data.customName=request.name.substr(0,31);
        item.team=request.team;item.equip=request.equip;
        if(!CallCreate(&item.data)) {SetStatus(std::string("Item creation failed: ")+GameInv::LastError());continue;}
        if(item.equip)for(auto& prior:localItems)if(prior.second.team==item.team && prior.second.data.definition==definition)prior.second.equip=false;
        localItems[item.data.id]=item;Save();
        if(item.equip) {
            const auto slot=GameInv::DefaultSlot(item.data.id);
            if(slot.empty() || !GameInv::LoadoutEquip(item.team==3?"ct":"t",item.data.id,slot.c_str())) {
                localItems[item.data.id].equip=false;Save();
                SetStatus("Item added. CS2 could not equip it in this loadout; try from the main menu.");continue;
            }
        }
        SetStatus(item.equip?"Local item added and equipped.":"Added to your local CS2 inventory.");
    }
    std::deque<EquipEvent> events;
    {std::lock_guard<std::mutex> lock(mutex);events.swap(equipEvents);}
    for(const auto& event:events) {
        const auto key=std::make_pair(event.team,event.slot);
        const auto previous=equippedSlots.find(key);
        if(previous!=equippedSlots.end())if(auto old=localItems.find(previous->second);old!=localItems.end())old->second.equip=false;
        equippedSlots[key]=event.id;
        if(auto own=localItems.find(event.id);own!=localItems.end()) {own->second.team=event.team;own->second.equip=true;}
    }
    if(!events.empty())Save();
    ApplyOwnedWeapons();
}
bool GuardedTick() {
    __try {Tick();return true;}
    __except(local_memory::Filter(GetExceptionCode())) {return false;}
}
bool __fastcall Equip(void* api,const char* team,const char* id,const char* slot) {
    const bool result=originalEquip(api,team,id,slot);
    if(result && team && id && slot) {
        const int side=std::strcmp(team,"ct")==0?3:std::strcmp(team,"t")==0?2:0;
        if(side) {std::lock_guard<std::mutex> lock(mutex);if(equipEvents.size()<128)equipEvents.push_back({side,_strtoui64(id,nullptr,10),std::string(slot).substr(0,64)});}
    }
    return result;
}
void __fastcall Frame(void* instance,int stage) {
    original(instance,stage);
    // Menu-only sessions can skip render-end notifications. Match Lootline's
    // frame-stage fallback for inventory requests; native model refresh stays on the game thread.
    bool work=false;{std::lock_guard<std::mutex> lock(mutex);work=!pending.empty() || !equipEvents.empty();}
    if((stage==6 || !inventoryLoaded || work || (stopping && !cleaned)) && !GuardedTick())
        SetStatus("Skins: an engine pointer became unavailable; update skipped.");
}
}
namespace skin_runtime {
void Queue(ItemRequest request) {
    std::lock_guard<std::mutex> lock(mutex);
    if(!std::isfinite(request.wear) || request.paintKit<=0 || request.paintKit>100000 ||
       (request.team!=2 && request.team!=3)) {status="Invalid finish, wear or team selection.";return;}
    if(pending.size()>=32){status="Please wait for the pending items to finish.";return;}
    pending.push_back(std::move(request));status="Queued for the game's inventory update.";
}
void Update() {
    submit=Queue;statusProvider=Status;
    if(installed || attempted)return;
    bool requested=false;{std::lock_guard<std::mutex> lock(mutex);requested=!pending.empty();}
    if(!requested) {std::error_code error;requested=std::filesystem::exists(ConfigDirectory()/"local-inventory.txt",error) && !error;}
    if(!requested)return;
    attempted=true;
    if(!Supported()) {SetStatus("Skins: unsupported game build.");return;}
    using Factory=void*(__cdecl*)(const char*,int*);
    const auto factory=reinterpret_cast<Factory>(GetProcAddress(GetModuleHandleW(L"client.dll"),"CreateInterface"));
    I::Source2Client=factory?static_cast<CSource2Client*>(factory("Source2Client002",nullptr)):nullptr;
    if(!I::Source2Client){SetStatus("Skins: Source2Client interface unavailable.");return;}
    frameAddress=M::FindPattern("client.dll",Patterns::FrameStageNotify);
    buildSkin=reinterpret_cast<BuildFn>(M::FindPattern("client.dll",Patterns::BuildModernSkin));
    if(!frameAddress || !buildSkin){SetStatus("Skins: game functions did not match uniquely.");return;}
    if(MH_CreateHook(frameAddress,reinterpret_cast<void*>(Frame),reinterpret_cast<void**>(&original))!=MH_OK) {
        SetStatus("Skins: game-thread hook could not be created.");return;
    }
    if(MH_EnableHook(frameAddress)!=MH_OK){MH_RemoveHook(frameAddress);SetStatus("Skins: game-thread hook could not be enabled.");return;}
    installed=true;
    equipAddress=GameInv::LoadoutEquipFunction();
    if(equipAddress && MH_CreateHook(equipAddress,reinterpret_cast<void*>(Equip),reinterpret_cast<void**>(&originalEquip))==MH_OK) {
        if(MH_EnableHook(equipAddress)==MH_OK)equipHookInstalled=true;
        else MH_RemoveHook(equipAddress);
    }
}
bool Stop() {
    if(!installed)return true;
    stopping=true;
    const auto deadline=GetTickCount64()+3000;
    while(!cleaned && GetTickCount64()<deadline)Sleep(10);
    if(!cleaned)return false;
    const auto result=MH_DisableHook(frameAddress);
    const auto equip=equipHookInstalled?MH_DisableHook(equipAddress):MH_OK;
    return (result==MH_OK || result==MH_ERROR_DISABLED) && (equip==MH_OK || equip==MH_ERROR_DISABLED);
}
std::string Status(){std::lock_guard<std::mutex> lock(mutex);return status;}
}
