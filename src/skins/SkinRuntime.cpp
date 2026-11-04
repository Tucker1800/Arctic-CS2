#include "src/skins/SkinRuntime.hpp"
#include "src/visuals/environment/NightMode.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "src/skins/MusicKits.hpp"
#include "src/memory/LocalMemory.hpp"
#include "src/settings/AppConfig.hpp"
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
using FindHudFn=uintptr_t(__fastcall*)(const char*);
using ClearHudFn=void(__fastcall*)(uintptr_t,std::int32_t,std::int64_t);
FindHudFn findHud=nullptr;ClearHudFn clearHud=nullptr;
void* frameAddress=nullptr;
std::mutex mutex;
std::deque<skin_runtime::ItemRequest> pending;
std::string status="Select a finish, then add it to your local inventory.";
bool installed=false,attempted=false,inventoryInitialized=false,inventoryLoaded=false;
ULONGLONG inventoryRetryAt=0;
std::atomic<bool> stopping{false},cleaned{false};
std::atomic<bool> inspectRequested{false},skinBindingsReady{false};
skin_runtime::CurrentItem currentItem;
struct LocalItem {GameInv::NewItem data;int team=2;bool equip=false;};
std::map<std::pair<int,std::uint16_t>,GameInv::NewItem> liveSelections;
std::map<std::uint64_t,LocalItem> localItems; // Accessed only on the game thread.
struct AttributeVector {int count=0,pad=0;uintptr_t data=0;int capacity=0,flags=0;};
struct Attribute {std::byte pad[48]{};std::uint16_t definition=0;std::uint16_t reserved=0;float value=0,initial=0;int currency=0;bool bonus=false;std::byte tail[7]{};};
static_assert(sizeof(Attribute)==72 && sizeof(AttributeVector)==24);
using AllocFn=void*(__cdecl*)(std::size_t);
struct WeaponBackup {
    uintptr_t item=0;std::uint16_t definition=0;std::uint64_t id=0,applied=0;
    std::uint32_t account=0,high=0,low=0;int quality=0;
    AttributeVector attributes{},networked{};uintptr_t customAttributes=0,lastHud=0;
    std::byte fallback[16]{},name[161]{};bool initialized=false,disallow=false,restoreMaterial=false;
    bool materialReady=false;
};
std::map<uintptr_t,WeaponBackup> backups;
constexpr std::uint64_t IdBase=0x0000710000000000ull;
std::uint64_t nextId=IdBase;

template<class T> bool Read(uintptr_t at,T& value){return local_memory::Read(at,&value,sizeof(value));}
template<class T> bool Write(uintptr_t at,const T& value){return local_memory::Write(at,&value,sizeof(value));}
void SetStatus(std::string text){std::lock_guard<std::mutex> lock(mutex);status=std::move(text);}

std::uint16_t Definition(std::string id) {
    if(id.rfind("weapon_",0)==0)id.erase(0,7);
    if(id=="base_weapon-weapon_knife")id="knife";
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
        {"specialist_gloves",5034},{"studded_hydra_gloves",5035},{"studded_brokenfang_gloves",4725}};
    auto found=ids.find(id);return found==ids.end()?0:found->second;
}
std::uint16_t SkinSelectionKey(std::uint16_t definition) {
    return definition==42 || definition==59 || (definition>=500 && definition<600)?42:definition;
}
bool CallCreate(const GameInv::NewItem* item) {
    __try {return GameInv::CreateItem(*item);}
    __except(local_memory::Filter(GetExceptionCode())) {return false;}
}
// A successful cache insertion is not proof that the item view exposes its
// requested paint attributes. Fail closed rather than sending partially
// painted items to the material builder.
bool VerifyCreatedFinish(const GameInv::NewItem& requested) {
    if(requested.paintKit<=0)return true;
    GameInv::ItemSnapshot seen;
    if(!GameInv::ReadItem(requested.id,seen)) {
        SetStatus("Skins: created inventory item cannot be read back; finish not applied.");
        return false;
    }
    if(seen.definition!=requested.definition || seen.paintKit!=requested.paintKit ||
       seen.seed!=requested.seed || std::fabs(seen.wear-requested.wear)>0.005f) {
        SetStatus("Skins: item paint mismatch (requested kit "+std::to_string(requested.paintKit)+
                  ", inventory kit "+std::to_string(seen.paintKit)+", seed "+std::to_string(seen.seed)+
                  ", wear "+std::to_string(seen.wear)+"). Finish not applied.");
        return false;
    }
    return true;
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
bool RefreshHudLabel(uintptr_t weapon,uintptr_t list) {
    if(!findHud || !clearHud)return false;
    __try {
        const auto element=findHud("HudWeaponSelection");
        if(element<0x98)return false;
        const auto selection=element-0x98;int count=0;uintptr_t entries=0;
        if(!Read(selection+0x50,count) || count<1 || count>64 || !Read(selection+0x58,entries) || !entries)return false;
        for(int i=count-1;i>=0;--i) {
            std::uint32_t handle=0;
            if(Read(entries+uintptr_t(i)*0x48+0x38,handle) && Resolve(list,handle)==weapon) {clearHud(selection,i,0);return true;}
        }
    } __except(local_memory::Filter(GetExceptionCode())) {return false;}
    return false;
}
uintptr_t HudWeapon(uintptr_t pawn,uintptr_t weapon,uintptr_t list) {
    // Pawn HUD-arms handle offset is validated from the live schema before use.
    std::uint32_t armsHandle=0;uintptr_t arms=0,node=0,child=0;
    if(!Read(pawn+7592,armsHandle) || !(arms=Resolve(list,armsHandle)) || !Read(arms+816,node) || !node || !Read(node+64,child))return 0;
    for(int i=0;child && i<128;++i) {
        uintptr_t entity=0,next=0;std::uint32_t owner=0;
        if(Read(child+48,entity) && entity && Read(entity+1312,owner) && Resolve(list,owner)==weapon)return entity;
        if(!Read(child+72,next) || next==child)break;child=next;
    }
    return 0;
}
struct SkinBindings { uintptr_t client=0,pawn=0,list=0; };
bool ResolveBindings(SkinBindings& out) {
    const auto client=reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll"));
    const auto engine=reinterpret_cast<uintptr_t>(GetModuleHandleW(L"engine2.dll"));
    if(!client || !engine)return false;
    const auto offsets=runtime_offsets::Current();
    const bool schema=offsets && offsets->skinLayoutReady && offsets->client==client && offsets->engine==engine &&
        offsets->schema==reinterpret_cast<uintptr_t>(GetModuleHandleW(L"schemasystem.dll"));
    int build=0;
    const auto buildOffset=schema?offsets->Global("dwBuildNumber"):build_compatibility::buildNumberOffset;
    if(!Read(engine+buildOffset,build))return false;
    if(schema && build==offsets->build && build==build_compatibility::schemaLayoutBuild) {
        out={client,offsets->Global("dwLocalPlayerPawn"),offsets->Global("dwEntityList")};
        return out.pawn && out.list;
    }
    if(!build_compatibility::SupportsLegacySkins(build))return false;
    out={client,build_compatibility::localPawnOffset,build_compatibility::LegacySkinEntityList(build)};
    return true;
}
bool Supported() { SkinBindings bindings;return ResolveBindings(bindings); }
void Save() {
    try {
        std::filesystem::create_directories(ConfigDirectory());
        std::ofstream file(ConfigDirectory()/"local-inventory.txt",std::ios::trunc);
        file<<"ARCTIC_LOCAL_INVENTORY_2\n";
        for(const auto& [id,item]:localItems) {
            const auto& d=item.data;
            file<<id<<' '<<d.definition<<' '<<d.paintKit<<' '<<d.seed<<' '<<d.wear<<' '<<d.statTrak<<' '
                <<d.quality<<' '<<d.rarity<<' '<<item.team<<' '<<item.equip<<' '<<d.musicKit<<' '<<std::quoted(d.customName)<<'\n';
        }
    } catch(...) {SetStatus("Local item created, but the inventory file could not be saved.");}
}
void LoadSaved() {
    inventoryLoaded=true;
    std::ifstream file(ConfigDirectory()/"local-inventory.txt");std::string header;
    if(!std::getline(file,header))return;
    const bool modern=header=="ARCTIC_LOCAL_INVENTORY_2";
    if(!modern && header!="ARCTIC_LOCAL_INVENTORY_1")return;
    for(int count=0;count<4096;++count) {
        LocalItem item;auto& d=item.data;unsigned definition=0;
        if(!(file>>d.id>>definition>>d.paintKit>>d.seed>>d.wear>>d.statTrak>>d.quality>>d.rarity>>item.team>>item.equip))break;
        if(modern && !(file>>d.musicKit))break;
        if(!(file>>std::quoted(d.customName)))break;
        if(d.id<=IdBase || d.id>=IdBase+0x100000000ull || !definition || definition>65535 ||
           d.paintKit<0 || d.paintKit>100000 || d.seed<0 || d.seed>1000 ||
           !std::isfinite(d.wear) || d.wear<0 || d.wear>1 || d.customName.size()>31 ||
           (definition==1314 ? (item.team!=0 || !music_kits::Valid(d.musicKit)) :
                               (item.team!=2 && item.team!=3)))continue;
        d.definition=static_cast<std::uint16_t>(definition);nextId=std::max(nextId,d.id);
        if(d.definition==1314 && d.statTrak)d.statTrakType=1; // Music counts MVP awards.
        if(!GameInv::HasItem(d.id) && CallCreate(&d)) {
            if(!VerifyCreatedFinish(d)) {GameInv::RemoveItem(d.id);continue;}
            localItems[d.id]=item;
            if(item.equip) {
                auto slot=GameInv::DefaultSlot(d.id);
                if(d.definition==1314 && slot.empty())slot="musickit";
                if(slot.empty() || !GameInv::LoadoutEquip(d.definition==1314?"noteam":item.team==3?"ct":"t",
                   d.id,slot.c_str()))localItems[d.id].equip=false;
            }
        }
    }
}
void RestoreWeapon(uintptr_t weapon,const WeaponBackup& saved) {
    std::uint64_t current=0;std::uint16_t definition=0;
    if(!Read(saved.item+442,definition) || definition!=saved.definition ||
       !Read(saved.item+456,current) || current!=saved.applied)return;
    Write(saved.item+456,saved.id);Write(saved.item+464,saved.high);Write(saved.item+468,saved.low);Write(saved.item+472,saved.account);
    Write(saved.item+528,saved.attributes);Write(saved.item+648,saved.networked);
    Write(saved.item+444,saved.quality);Write(saved.item+488,saved.initialized);Write(saved.item+489,saved.disallow);Write(saved.item+440,saved.restoreMaterial);
    local_memory::Write(weapon+6312,saved.fallback,sizeof(saved.fallback));
    local_memory::Write(saved.item+760,saved.name,sizeof(saved.name));Write(saved.item+512,uintptr_t(0));
    if(buildSkin) {
        CallBuild(saved.item,weapon);
        SkinBindings bindings;
        uintptr_t pawn=0,list=0;
        if(ResolveBindings(bindings) && Read(bindings.client+bindings.pawn,pawn) && pawn &&
           Read(bindings.client+bindings.list,list)) {
            if(const auto hud=HudWeapon(pawn,weapon,list))CallBuild(saved.item,hud);
            RefreshHudLabel(weapon,list);
        }
    }
}
void CleanupGame() {
    for(const auto& [weapon,saved]:backups)RestoreWeapon(weapon,saved);
    backups.clear();
    for(const auto& [id,item]:localItems)GameInv::RemoveItem(id);
    for(const auto& entry:liveSelections)GameInv::RemoveItem(entry.second.id);
    localItems.clear();liveSelections.clear();cleaned=true;
}
void CaptureCurrentItem() {
    skin_runtime::CurrentItem result;
    SkinBindings bindings;
    uintptr_t pawn=0,services=0,list=0;std::uint32_t handle=0;
    if(ResolveBindings(bindings) && Read(bindings.client+bindings.pawn,pawn) && pawn &&
       Read(pawn+4848,services) && services && Read(services+96,handle) &&
       Read(bindings.client+bindings.list,list)) {
        const auto weapon=Resolve(list,handle);
        // An ordinary equipped weapon may have a stock/faux item ID which is
        // not returned by the local inventory cache. Identify the held model
        // from its item-view definition first; paint inspection is optional.
        std::uint16_t definition=0;
        if(weapon && Read(weapon+4752+80+442,definition) && definition) {
            result.valid=true;result.definition=definition;
            std::uint64_t id=0;
            GameInv::ItemSnapshot item;
            if(Read(weapon+4752+80+456,id) && GameInv::ReadItem(id,item) &&
               item.definition==definition) {
                result.paintKit=item.paintKit;result.seed=item.seed;result.wear=item.wear;
                result.statTrak=item.quality==9;result.name=item.customName;
            }
        }
    }
    std::lock_guard<std::mutex> lock(mutex);currentItem=std::move(result);
}
// Stage zero applies all items for callers that already own a safe update context.
void ApplyOwnedWeapons(int stage=0) {
    SkinBindings bindings;
    if(!buildSkin || !ResolveBindings(bindings))return;
    uintptr_t pawn=0,list=0,services=0;
    std::uint8_t team=0;
    if(!Read(bindings.client+bindings.pawn,pawn) || !pawn || !Read(pawn+999,team) || (team!=2 && team!=3) ||
       !Read(bindings.client+bindings.list,list) || !list || !Read(pawn+4848,services) || !services)return;
    std::uint32_t handles[65]{};
    int count=0;
    std::uint32_t active=0;
    if(Read(services+96,active) && active && active!=0xffffffffu)handles[count++]=active;
    int ownedCount=0;uintptr_t data=0;
    if(Read(services+72,ownedCount) && ownedCount>0 && ownedCount<=64 && Read(services+80,data) && data) {
        for(int i=0;i<ownedCount;++i) {
            std::uint32_t handle=0;
            if(Read(data+4*i,handle) && handle && handle!=0xffffffffu && handle!=active)handles[count++]=handle;
        }
    }
    for(int i=0;i<count;++i) {
        const uintptr_t weapon=Resolve(list,handles[i]),item=weapon+4752+80;
        std::uint16_t definition=0;if(!weapon || !Read(item+442,definition))continue;
        const bool knife=definition==42 || definition==59 || (definition>=500 && definition<600);
        if(stage && knife!=(stage==6))continue;
        const GameInv::NewItem* chosen=nullptr;
        for(const auto& entry:localItems)if(entry.second.equip && entry.second.team==team && entry.second.data.definition==definition)chosen=&entry.second.data;
        auto selection=liveSelections.find({team,knife?std::uint16_t(42):definition});
        if(selection==liveSelections.end())selection=liveSelections.find({0,knife?std::uint16_t(42):definition});
        if(selection!=liveSelections.end())chosen=&selection->second;
        if(chosen && knife && chosen->definition!=definition) {
            SetStatus("Knife model swap is not implemented; keeping your current knife instead of applying the wrong model's finish.");
            continue;
        }
        if(!chosen) {
            if(auto prior=backups.find(weapon);prior!=backups.end()) {RestoreWeapon(weapon,prior->second);backups.erase(prior);}
            continue;
        }
        std::uint64_t id=0;std::uint32_t high=0;int paint=0;
        if(!Read(item+456,id))continue;
        if(id==chosen->id && Read(item+464,high) && high==0xffffffffu && Read(weapon+6312,paint) && paint==chosen->paintKit) {
            auto prior=backups.find(weapon);AttributeVector current{};int seed=0,stat=0;float wear=0;
            if(prior!=backups.end() && prior->second.materialReady && Read(item+528,current) && current.data==prior->second.customAttributes &&
               Read(weapon+6316,seed) && seed==chosen->seed && Read(weapon+6320,wear) && wear==chosen->wear &&
               Read(weapon+6324,stat) && stat==(chosen->statTrak?chosen->statTrakKills:-1)) {
                const auto hud=HudWeapon(pawn,weapon,list);
                if(hud!=prior->second.lastHud) {
                    if(!hud || CallBuild(item,hud)) {
                        prior->second.lastHud=hud;RefreshHudLabel(weapon,list);
                    } else prior->second.materialReady=false;
                }
                continue;
            }
        }
        WeaponBackup saved; saved.item=item;saved.definition=definition;saved.id=id;saved.applied=chosen->id;
        if(auto prior=backups.find(weapon);prior!=backups.end() && prior->second.item==item && prior->second.definition==definition && prior->second.applied==id) {
            saved=prior->second;saved.applied=chosen->id;
        } else {
            if(!Read(item+472,saved.account) || !Read(item+464,saved.high) || !Read(item+468,saved.low) ||
               !Read(item+528,saved.attributes) || !Read(item+648,saved.networked) || !Read(item+444,saved.quality) ||
               !Read(item+488,saved.initialized) || !Read(item+489,saved.disallow) || !Read(item+440,saved.restoreMaterial) ||
               !local_memory::Read(weapon+6312,saved.fallback,sizeof(saved.fallback)) || !local_memory::Read(item+760,saved.name,sizeof(saved.name)))continue;
            const auto alloc=reinterpret_cast<AllocFn>(GetProcAddress(GetModuleHandleW(L"tier0.dll"),"MemAlloc_AllocFunc"));
            if(!alloc)continue;
            saved.customAttributes=reinterpret_cast<uintptr_t>(alloc(16*sizeof(Attribute)));
            if(!saved.customAttributes)continue;
        }
        Attribute attributes[16]{};int count=0;
        auto attribute=[&](std::uint16_t index,float value){auto& a=attributes[count++];a.definition=index;a.value=a.initial=value;};
        if(chosen->paintKit>0) {attribute(6,float(chosen->paintKit));attribute(7,float(chosen->seed));attribute(8,chosen->wear);}
        if(chosen->statTrak) {float kills=0;std::memcpy(&kills,&chosen->statTrakKills,4);attribute(80,kills);attribute(81,0.f);}
        AttributeVector vector{count,0,saved.customAttributes,16,0x40000000};
        if(!local_memory::Write(saved.customAttributes,attributes,sizeof(attributes)))continue;
        backups[weapon]=saved;
        // Previously individual failures were ignored, leaving a weapon with
        // only some of its paint fields changed and potentially bad materials.
        const bool wrote =
            Write(item+456,chosen->id) &&
            Write(item+464,std::uint32_t(0xffffffff)) &&
            Write(item+468,std::uint32_t(chosen->id)) &&
            Write(item+528,vector) &&
            Write(item+648,AttributeVector{}) &&
            Write(item+488,true) && Write(item+489,false) &&
            Write(item+440,true) && Write(item+444,chosen->statTrak?9:0) &&
            Write(weapon+6312,chosen->paintKit) &&
            Write(weapon+6316,chosen->seed) &&
            Write(weapon+6320,chosen->wear) &&
            Write(weapon+6324,chosen->statTrak?chosen->statTrakKills:-1);
        char name[161]{};std::memcpy(name,chosen->customName.data(),std::min(chosen->customName.size(),sizeof(name)-1));
        if(!wrote || !local_memory::Write(item+760,name,sizeof(name)) ||
           !Write(item+512,uintptr_t(0))) {
            RestoreWeapon(weapon,saved);
            backups.erase(weapon);
            SetStatus("Skins: a weapon paint-field write failed; original item restored where possible.");
            continue;
        }
        const bool built=CallBuild(item,weapon);
        const auto hud=HudWeapon(pawn,weapon,list);
        const bool hudBuilt=!hud || CallBuild(item,hud);
        backups[weapon].lastHud=hud;
        backups[weapon].materialReady=built && hudBuilt;
        if(!built || !hudBuilt) {
            SetStatus("Skins: material rebuild call failed; weapon appearance may not match.");
        } else {
            SetStatus("Skins: finish fields applied; verify material appearance in game.");
        }
        RefreshHudLabel(weapon,list);
    }
}
void Tick() {
    if(stopping) {
        night_mode::RestoreGameThread(); // Restore exposure before game-thread hook stops.
        CleanupGame();return;
    }
    // Post-processing is independent of weapon inventory and ESP enablement.
    night_mode::TickGameThread();
    if(!skinBindingsReady.load() || !Supported())return;
    // Held-weapon detection must work even while the local inventory is loading.
    CaptureCurrentItem();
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
        if(request.action==skin_runtime::Action::MusicAdd || request.action==skin_runtime::Action::MusicRemove) {
            if(!music_kits::Valid(request.musicKit)) {SetStatus("Music kit: unknown kit ID.");continue;}
            if(request.action==skin_runtime::Action::MusicRemove) {
                int removed=0;
                for(auto it=localItems.begin();it!=localItems.end();) {
                    if(it->second.data.definition==1314 && it->second.data.musicKit==request.musicKit) {
                        if(it->second.equip)GameInv::LoadoutEquip("noteam",0,"musickit");
                        if(GameInv::RemoveItem(it->first)) {it=localItems.erase(it);++removed;continue;}
                    }
                    ++it;
                }
                if(removed)Save();
                SetStatus(removed?"Music kit removed from local inventory.":"Music kit not found in local inventory.");
                continue;
            }
            LocalItem kit;
            do {kit.data.id=++nextId;}while(GameInv::HasItem(kit.data.id));
            kit.data.definition=1314;kit.data.musicKit=request.musicKit;
            kit.data.quality=request.statTrak?9:4;
            kit.data.statTrak=request.statTrak;
            kit.data.statTrakType=1; // MVP score counter for StatTrak music kits.
            kit.data.rarity=3;kit.team=0;kit.equip=request.equip;
            if(!CallCreate(&kit.data)) {
                SetStatus(std::string("Music kit creation failed: ")+GameInv::LastError());continue;
            }
            if(kit.equip) {
                auto slot=GameInv::DefaultSlot(kit.data.id);
                if(slot.empty())slot="musickit";
                if(!GameInv::LoadoutEquip("noteam",kit.data.id,slot.c_str())) {
                    kit.equip=false;
                    SetStatus("Music kit added, but automatic equipping failed. Try the main-menu loadout.");
                } else {
                    for(auto& prior:localItems)
                        if(prior.second.data.definition==1314)prior.second.equip=false;
                    SetStatus("Music kit added and equipped locally.");
                }
            } else SetStatus("Music kit added to local inventory.");
            localItems[kit.data.id]=std::move(kit);
            Save();
            continue;
        }
        const auto definition=Definition(request.weaponId);
        if(!definition) {SetStatus("This catalogue item does not yet have a verified item definition.");continue;}
        const auto knifeKey=SkinSelectionKey(definition);
        if(request.action==skin_runtime::Action::Clear) {
            if(auto old=liveSelections.find({request.team,knifeKey});old!=liveSelections.end())GameInv::RemoveItem(old->second.id);
            liveSelections.erase({request.team,knifeKey});
            SetStatus("Live finish override cleared.");continue;
        }
        if(request.action==skin_runtime::Action::Remove) {
            for(auto it=localItems.begin();it!=localItems.end();) {
                if(it->second.data.definition==definition && it->second.data.paintKit==request.paintKit && GameInv::RemoveItem(it->first))it=localItems.erase(it);else ++it;
            }
            Save();SetStatus("Removed matching local inventory copies.");continue;
        }
        if(request.action==skin_runtime::Action::Select) {
            const int side=request.team;
            GameInv::NewItem selected;do {selected.id=++nextId;}while(GameInv::HasItem(selected.id));
            selected.definition=definition;
            selected.paintKit=request.paintKit;selected.seed=std::clamp(request.seed,0,1000);selected.wear=std::clamp(request.wear,0.f,1.f);
            selected.statTrak=request.statTrak;selected.customName=request.name.substr(0,31);
            selected.quality=request.statTrak?9:(knifeKey==42?3:4);
            // BuildModernSkin resolves item IDs through the local inventory.
            // Previously these live IDs were invented but never registered.
            if(!CallCreate(&selected)) {SetStatus(std::string("Finish could not be created: ")+GameInv::LastError());continue;}
            if(!VerifyCreatedFinish(selected)) {GameInv::RemoveItem(selected.id);continue;}
            if(auto old=liveSelections.find({side,knifeKey});old!=liveSelections.end())GameInv::RemoveItem(old->second.id);
            liveSelections[{side,knifeKey}]=std::move(selected);
            SetStatus("Live finish selected; your owned weapon/knife model is retained.");continue;
        }
        LocalItem item;do {item.data.id=++nextId;}while(GameInv::HasItem(item.data.id));item.data.definition=definition;item.data.paintKit=request.paintKit;
        item.data.seed=std::clamp(request.seed,0,1000);item.data.wear=std::clamp(request.wear,0.f,1.f);
        item.data.statTrak=request.statTrak;item.data.quality=request.statTrak?9:definition>=500?3:4;
        item.data.rarity=std::clamp(request.rarity,1,6);item.data.customName=request.name.substr(0,31);
        item.team=request.team;item.equip=request.equip;
        if(!CallCreate(&item.data)) {SetStatus(std::string("Item creation failed: ")+GameInv::LastError());continue;}
        if(!VerifyCreatedFinish(item.data)) {GameInv::RemoveItem(item.data.id);continue;}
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
bool GuardedApplyWeapons(int stage) {
    __try {ApplyOwnedWeapons(stage);return true;}
    __except(local_memory::Filter(GetExceptionCode())) {return false;}
}
void __fastcall Frame(void* instance,int stage) {
    // Match the reference timing: knives at stage 6 and guns at stage 7,
    // before the original callback updates the render model.
    if((stage==6 || stage==7) && !stopping && skinBindingsReady && inventoryLoaded &&
       (!liveSelections.empty() || !localItems.empty() || !backups.empty()) && !GuardedApplyWeapons(stage))
        SetStatus("Skins: material update failed at the game frame stage.");
    original(instance,stage);
    // Menu-only sessions can skip render-end notifications. Match Lootline's
    // frame-stage fallback for inventory requests.
    bool work=false;{std::lock_guard<std::mutex> lock(mutex);work=!pending.empty() || !equipEvents.empty();}
    if((stage==7 || !inventoryLoaded || work || (stopping && !cleaned)) && !GuardedTick())
        SetStatus("Skins: an engine pointer became unavailable; update skipped.");
}
}
namespace skin_runtime {
CurrentItem Current(){inspectRequested=true;std::lock_guard<std::mutex> lock(mutex);return currentItem;}
std::uint16_t DefinitionIndex(const std::string& id){return Definition(id);}
void Queue(ItemRequest request) {
    std::lock_guard<std::mutex> lock(mutex);
    const bool music=request.action==Action::MusicAdd || request.action==Action::MusicRemove;
    if(music && !music_kits::Valid(request.musicKit)) {
        status="Music kit: unknown kit ID.";return;
    }
    if(!music && (!std::isfinite(request.wear) || request.paintKit<0 || request.paintKit>100000 ||
       (request.team!=2 && request.team!=3 && !((request.action==Action::Select || request.action==Action::Clear) && request.team==0)))) {status="Invalid finish, wear or team selection.";return;}
    if(request.action==Action::Select || request.action==Action::Clear)for(auto it=pending.begin();it!=pending.end();) {
        if((it->action==Action::Select || it->action==Action::Clear) && it->team==request.team &&
           SkinSelectionKey(Definition(it->weaponId))==SkinSelectionKey(Definition(request.weaponId)))it=pending.erase(it);else ++it;
    }
    if(pending.size()>=32){status="Please wait for the pending items to finish.";return;}
    pending.push_back(std::move(request));status="Queued for the game's inventory update.";
}
void Update() {
    submit=Queue;statusProvider=Status;
    if(attempted || skinBindingsReady.load())return;
    bool requested=inspectRequested;{std::lock_guard<std::mutex> lock(mutex);requested=requested || !pending.empty();}
    if(!requested) {std::error_code error;requested=std::filesystem::exists(ConfigDirectory()/"local-inventory.txt",error) && !error;}
    // Enable game-thread updates for Night Mode even without a skin selection.
    requested=requested || night_mode::NeedsTick();
    if(!requested)return;
    const auto snapshot=runtime_offsets::Current();
    const bool skinsSupported=Supported();
    if(!skinsSupported) {
        if(snapshot && snapshot->build==build_compatibility::schemaLayoutBuild)
            SetStatus("Skins: waiting for a matching item schema and runtime offsets.");
        else
            SetStatus("Skins: unsupported game build or runtime offsets still loading.");
        if(installed || !night_mode::NeedsTick() || !snapshot ||
           snapshot->build!=build_compatibility::schemaLayoutBuild)return;
        frameAddress=M::FindPattern("client.dll",Patterns::FrameStageNotify);
        if(!frameAddress ||
           reinterpret_cast<uintptr_t>(frameAddress)!=snapshot->client+build_compatibility::schemaFrameStageOffset) {
            attempted=true;SetStatus("Night Mode: unsupported frame-stage entry.");
            return;
        }
        if(MH_CreateHook(frameAddress,reinterpret_cast<void*>(Frame),reinterpret_cast<void**>(&original))!=MH_OK) {
            SetStatus("Night Mode: game-thread hook could not be created.");
            return;
        }
        if(MH_EnableHook(frameAddress)!=MH_OK) {
            MH_RemoveHook(frameAddress);
            SetStatus("Night Mode: game-thread hook could not be enabled.");
            return;
        }
        installed=true;
        return;
    }
    attempted=true;
    using Factory=void*(__cdecl*)(const char*,int*);
    const auto factory=reinterpret_cast<Factory>(GetProcAddress(GetModuleHandleW(L"client.dll"),"CreateInterface"));
    I::Source2Client=factory?static_cast<CSource2Client*>(factory("Source2Client002",nullptr)):nullptr;
    if(!I::Source2Client){SetStatus("Skins: Source2Client interface unavailable.");return;}
    const auto frame=M::FindPattern("client.dll",Patterns::FrameStageNotify);
    if(!frame || (installed && frame!=frameAddress) ||
       (snapshot && snapshot->build==build_compatibility::schemaLayoutBuild &&
        reinterpret_cast<uintptr_t>(frame)!=snapshot->client+build_compatibility::schemaFrameStageOffset)) {
        SetStatus("Skins: frame-stage entry did not match the verified layout.");return;
    }
    buildSkin=reinterpret_cast<BuildFn>(M::FindPattern("client.dll",Patterns::BuildModernSkin));
    findHud=reinterpret_cast<FindHudFn>(M::FindPattern("client.dll",Patterns::FindHudElement));
    if(const auto call=M::FindPattern("client.dll",Patterns::ClearHudWeapon)) {
        std::int32_t displacement=0;if(Read(reinterpret_cast<uintptr_t>(call)+1,displacement))
            clearHud=reinterpret_cast<ClearHudFn>(call+5+displacement);
    }
    if(!buildSkin){SetStatus("Skins: material rebuild signature did not match uniquely.");return;}
    if(!installed) {
        frameAddress=frame;
        if(MH_CreateHook(frameAddress,reinterpret_cast<void*>(Frame),reinterpret_cast<void**>(&original))!=MH_OK) {
            SetStatus("Skins: game-thread hook could not be created.");return;
        }
        if(MH_EnableHook(frameAddress)!=MH_OK){MH_RemoveHook(frameAddress);SetStatus("Skins: game-thread hook could not be enabled.");return;}
        installed=true;
    }
    equipAddress=GameInv::LoadoutEquipFunction();
    if(equipAddress && MH_CreateHook(equipAddress,reinterpret_cast<void*>(Equip),reinterpret_cast<void**>(&originalEquip))==MH_OK) {
        if(MH_EnableHook(equipAddress)==MH_OK)equipHookInstalled=true;
        else MH_RemoveHook(equipAddress);
    }
    skinBindingsReady=true;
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
