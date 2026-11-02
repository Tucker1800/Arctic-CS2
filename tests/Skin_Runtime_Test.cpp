#include <windows.h>
#include <cstdlib>
#include <cstring>
#include <cwchar>
static HMODULE testClient=nullptr,testEngine=nullptr;
static decltype(&GetProcAddress) nativeProcAddress=&GetProcAddress;
static HMODULE MockModule(LPCWSTR name) {
    if(std::wcscmp(name,L"client.dll")==0)return testClient;
    if(std::wcscmp(name,L"engine2.dll")==0)return testEngine;
    return nullptr;
}
static void* __cdecl MockAllocate(size_t size){return std::calloc(1,size);}
static FARPROC MockProc(HMODULE module,LPCSTR name) {
    if(std::strcmp(name,"MemAlloc_AllocFunc")==0)return reinterpret_cast<FARPROC>(MockAllocate);
    return module?nativeProcAddress(module,name):nullptr;
}
#define GetModuleHandleW MockModule
#define GetProcAddress MockProc
#include "../SkinRuntime.cpp"
#undef GetModuleHandleW
#undef GetProcAddress
#include <cassert>
#include <limits>
#include <cstdio>
std::filesystem::path ConfigDirectory(){return std::filesystem::temp_directory_path()/"Arctic-inventory-test-no-profile";}
static std::vector<uintptr_t> rebuilt;
static uintptr_t fixtureHud=0;static int labelClears=0;
static uintptr_t __fastcall FindHudFixture(const char* name){assert(std::strcmp(name,"HudWeaponSelection")==0);return fixtureHud+0x98;}
static void __fastcall ClearHudFixture(uintptr_t selection,std::int32_t index,std::int64_t){assert(selection==fixtureHud && index==1);++labelClears;}
static bool failCreate=false,failBuild=false;static int equips=0;
namespace GameInv {
static std::map<std::uint64_t,NewItem> fixtureItems;
bool Initialize(){return true;}bool InventoryReady(){return true;}
std::uint32_t LocalAccountId(){return 777;}
const char* LastError(){return "fixture creation failure";}
bool HasItem(std::uint64_t id){return fixtureItems.count(id)!=0;}
bool CreateItem(const NewItem& item){if(failCreate)return false;return fixtureItems.emplace(item.id,item).second;}
bool RemoveItem(std::uint64_t id){return fixtureItems.erase(id)!=0;}
bool LoadoutEquip(const char*,std::uint64_t,const char*){++equips;return true;}
std::string DefaultSlot(std::uint64_t){return "melee";}void* LoadoutEquipFunction(){return nullptr;}
}
static void __fastcall BuildFixture(void*,void* model,std::uint32_t third,int size,bool fifth,bool sixth,const char* suffix,bool eighth) {
    assert(third==0 && size==2048 && !fifth && !sixth && suffix && !*suffix && eighth);
    if(failBuild){failBuild=false;RaiseException(EXCEPTION_ACCESS_VIOLATION,0,0,nullptr);}
    rebuilt.push_back(reinterpret_cast<uintptr_t>(model));
}
int main() {
    assert(Definition("weapon_ak47")==7);
    assert(Definition("weapon_m4a1_silencer")==60);
    assert(Definition("weapon_knife_butterfly")==515);
    assert(Definition("specialist_gloves")==5034);
    assert(Definition("unknown")==0);
    skin_runtime::ItemRequest request;request.weaponId="weapon_ak47";request.paintKit=711;
    request.wear=std::numeric_limits<float>::quiet_NaN();skin_runtime::Queue(request);assert(pending.empty());
    request.wear=.07f;request.team=9;skin_runtime::Queue(request);assert(pending.empty());
    request.team=2;request.paintKit=-1;skin_runtime::Queue(request);assert(pending.empty());
    request.paintKit=711;
    for(int i=0;i<40;++i)skin_runtime::Queue(request);
    assert(pending.size()==32 && skin_runtime::Status().find("wait")!=std::string::npos);
    pending.clear();request.action=skin_runtime::Action::Select;
    for(int i=0;i<100;++i){request.seed=i;skin_runtime::Queue(request);}
    assert(pending.size()==1 && pending.front().seed==99);
    pending.clear();request.paintKit=0;skin_runtime::Queue(request);
    assert(pending.size()==1);pending.clear();
    // Outside CS2, requesting an item must fail closed before any hook or cache write.
    skin_runtime::Queue(request);
    assert(!Supported());skin_runtime::Update();assert(!installed);
    assert(skin_runtime::Status().find("unsupported")!=std::string::npos);
    assert(skin_runtime::Stop());
    skin_runtime::Queue(request);assert(!attempted);pending.clear();
    testClient=static_cast<HMODULE>(VirtualAlloc(nullptr,42000000,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    testEngine=static_cast<HMODULE>(VirtualAlloc(nullptr,8000000,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    assert(testClient && testEngine);
    const auto client=reinterpret_cast<uintptr_t>(testClient),engine=reinterpret_cast<uintptr_t>(testEngine);
    std::vector<std::byte> pawnMemory(8192),weaponMemory(8192),armsMemory(1024),hudMemory(1500),chunkMemory(112*512);
    uintptr_t listMemory[4]{};std::byte servicesMemory[128]{},armsScene[128]{},hudScene[128]{};std::uint32_t handle=1;
    const auto pawn=reinterpret_cast<uintptr_t>(pawnMemory.data()),weapon=reinterpret_cast<uintptr_t>(weaponMemory.data());
    const auto arms=reinterpret_cast<uintptr_t>(armsMemory.data()),hud=reinterpret_cast<uintptr_t>(hudMemory.data());
    const auto list=reinterpret_cast<uintptr_t>(listMemory),chunk=reinterpret_cast<uintptr_t>(chunkMemory.data()),item=weapon+4832;
    Write(engine+7053352,14194);Write(client+39229640,pawn);Write(client+41020200,list);Write(list+16,chunk);
    Write(chunk+112,weapon);Write(chunk+224,arms);Write(pawn+999,std::uint8_t(2));
    Write(pawn+4848,reinterpret_cast<uintptr_t>(servicesMemory));Write(reinterpret_cast<uintptr_t>(servicesMemory)+72,1);
    Write(reinterpret_cast<uintptr_t>(servicesMemory)+80,reinterpret_cast<uintptr_t>(&handle));
    Write(pawn+7592,std::uint32_t(2));Write(arms+816,reinterpret_cast<uintptr_t>(armsScene));
    Write(reinterpret_cast<uintptr_t>(armsScene)+64,reinterpret_cast<uintptr_t>(hudScene));
    Write(reinterpret_cast<uintptr_t>(hudScene)+48,hud);Write(hud+1312,std::uint32_t(1));
    Write(item+442,std::uint16_t(515));Write(item+456,std::uint64_t(123));Write(item+468,std::uint32_t(123));
    Write(item+472,std::uint32_t(555));Write(weapon+6312,42);
    const std::uint64_t sentinel=0xfedcba9876543210ull;
    Write(item+512,sentinel);Write(item+528,sentinel);Write(item+648,sentinel);
    buildSkin=BuildFixture;
    std::byte selectionMemory[256]{},entriesMemory[0x48*2]{};
    fixtureHud=reinterpret_cast<uintptr_t>(selectionMemory);
    Write(fixtureHud+0x50,2);Write(fixtureHud+0x58,reinterpret_cast<uintptr_t>(entriesMemory));
    Write(reinterpret_cast<uintptr_t>(entriesMemory)+0x48+0x38,std::uint32_t(1));
    findHud=FindHudFixture;clearHud=ClearHudFixture;
    pending.clear();attempted=false;skin_runtime::Update();assert(!attempted && !installed);
    inventoryInitialized=inventoryLoaded=true;
    ApplyOwnedWeapons();std::uint64_t id=0;assert(Read(item+456,id) && id==123 && rebuilt.empty());
    request.action=skin_runtime::Action::Select;request.weaponId="weapon_knife_butterfly";
    request.paintKit=418;request.team=0;request.seed=17;request.wear=.12f;request.statTrak=true;
    skin_runtime::Queue(request);Tick();
    const auto selectedId=liveSelections.at({0,42}).id;
    std::uint32_t high=0,account=0;std::uint64_t value=0;
    assert(Read(item+456,id) && id==selectedId);
    assert(Read(item+464,high) && high==std::uint32_t(selectedId>>32) && high!=0xffffffffu);
    assert(Read(item+472,account) && account==777);
    assert(GameInv::fixtureItems.at(selectedId).paintKit==418);
    assert(Read(item+512,value) && value==sentinel);
    assert(Read(item+528,value) && value==sentinel);
    assert(Read(item+648,value) && value==sentinel);
    assert(rebuilt.size()==2 && rebuilt[0]==weapon && rebuilt[1]==hud);
    assert(labelClears==1 && equips==0);
    Tick();assert(rebuilt.size()==2);
    Write(reinterpret_cast<uintptr_t>(armsScene)+64,uintptr_t(0));Tick();
    Write(reinterpret_cast<uintptr_t>(armsScene)+64,reinterpret_cast<uintptr_t>(hudScene));Tick();
    // Missing HUD models are retried when they reappear after Apply.
    request.paintKit=419;skin_runtime::Queue(request);Tick();
    assert(backups.at(weapon).id==123);
    Write(reinterpret_cast<uintptr_t>(servicesMemory)+72,0);Tick();
    assert(Read(item+456,id) && id==123 && backups.empty()); // Dropped weapons restore immediately.
    Write(reinterpret_cast<uintptr_t>(servicesMemory)+72,1);Tick();
    request.action=skin_runtime::Action::Clear;skin_runtime::Queue(request);Tick();
    assert(Read(item+456,id) && id==123 && backups.empty());
    assert(Read(item+472,account) && account==555);
    assert(Read(item+512,value) && value==sentinel);
    request.action=skin_runtime::Action::Select;failCreate=true;skin_runtime::Queue(request);Tick();
    assert(Read(item+456,id) && id==123 && liveSelections.empty());failCreate=false;
    failBuild=true;skin_runtime::Queue(request);Tick();
    assert(Read(item+456,id) && id==123 && backups.empty());
    liveSelections.clear();
    request.weaponId="weapon_knife_karambit";skin_runtime::Queue(request);Tick();
    assert(Read(item+456,id) && id==123 && skin_runtime::Status().find("differs")!=std::string::npos);
    liveSelections.clear();request.weaponId="weapon_knife_butterfly";skin_runtime::Queue(request);Tick();
    Write(item+456,std::uint64_t(987));Tick();
    request.action=skin_runtime::Action::Clear;skin_runtime::Queue(request);Tick();
    assert(Read(item+456,id) && id==987); // Entity replacement updates the baseline.
    // Independent sides must not overwrite each other's queued requests.
    request.action=skin_runtime::Action::Select;request.team=2;skin_runtime::Queue(request);
    request.team=3;skin_runtime::Queue(request);assert(pending.size()==2);pending.clear();
    request.action=skin_runtime::Action::Select;request.team=0;skin_runtime::Queue(request);Tick();
    equipEvents.push_back({2,123,"melee"});Tick();
    assert(liveSelections.empty() && Read(item+456,id) && id==987);
    CleanupGame();assert(GameInv::fixtureItems.empty() && equips==0);
    VirtualFree(testClient,0,MEM_RELEASE);VirtualFree(testEngine,0,MEM_RELEASE);testClient=testEngine=nullptr;
    std::puts("PASS: explicit native item identity, eight material arguments, original skin restoration, untouched attribute buffers, no implicit activation, failure rollback, model compatibility and side isolation");
}
