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
#include "../src/skins/SkinRuntime.cpp"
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
static void __fastcall BuildFixture(void*,void* model,std::int64_t,int,char,char,void*) {rebuilt.push_back(reinterpret_cast<uintptr_t>(model));}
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
    pending.clear();
    request.weaponId="weapon_knife_butterfly";skin_runtime::Queue(request);
    request.weaponId="weapon_knife_karambit";skin_runtime::Queue(request);
    assert(pending.size()==1 && pending.front().weaponId==request.weaponId);
    request.team=3;skin_runtime::Queue(request);assert(pending.size()==2);
    request.team=2;request.weaponId="weapon_ak47";
    pending.clear();request.paintKit=0;skin_runtime::Queue(request);
    assert(pending.size()==1);pending.clear();
    // Outside CS2, requesting an item must fail closed before any hook or cache write.
    skin_runtime::Queue(request);
    assert(!Supported());skin_runtime::Update();assert(!installed);
    assert(skin_runtime::Status().find("unsupported")!=std::string::npos);
    assert(skin_runtime::Stop());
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
    GameInv::NewItem selected;selected.id=IdBase+1;selected.definition=515;selected.paintKit=418;selected.seed=17;selected.wear=.12f;
    selected.statTrak=true;selected.statTrakKills=7;selected.customName="Test knife";
    liveSelections[{0,42}]=selected;buildSkin=BuildFixture;
    std::byte selectionMemory[256]{},entriesMemory[0x48*2]{};
    fixtureHud=reinterpret_cast<uintptr_t>(selectionMemory);
    Write(fixtureHud+0x50,2);Write(fixtureHud+0x58,reinterpret_cast<uintptr_t>(entriesMemory));
    Write(reinterpret_cast<uintptr_t>(entriesMemory)+0x48+0x38,std::uint32_t(1));
    findHud=FindHudFixture;clearHud=ClearHudFixture;
    ApplyOwnedWeapons();
    int paint=0;std::uint16_t definition=0;std::uint32_t high=0;AttributeVector attributes{};
    assert(Read(item+442,definition) && definition==515);
    assert(Read(weapon+6312,paint) && paint==418);
    assert(Read(item+464,high) && high==0xffffffffu);
    assert(Read(item+528,attributes) && attributes.count==5);
    Attribute first{};assert(Read(attributes.data,first) && first.definition==6 && first.value==418.f);
    assert(rebuilt.size()==2 && rebuilt[0]==weapon && rebuilt[1]==hud);
    const auto buffer=backups.at(weapon).customAttributes;
    assert(labelClears==1);
    ApplyOwnedWeapons();assert(rebuilt.size()==2 && labelClears==1);
    // A failed material refresh must be retried even when all fields match.
    backups.at(weapon).materialReady=false;
    ApplyOwnedWeapons();assert(rebuilt.size()==4 && backups.at(weapon).materialReady);
    rebuilt.resize(2);labelClears=1;
    // Engine invalidates the attribute list without changing the item ID: replay it automatically.
    Write(item+528,AttributeVector{});ApplyOwnedWeapons();
    assert(Read(item+528,attributes) && attributes.data==buffer && attributes.count==5);
    assert(rebuilt.size()==4 && labelClears==2);
    // Same saved finish must follow a rebuilt first-person model without another click.
    Write(reinterpret_cast<uintptr_t>(armsScene)+64,uintptr_t(0));ApplyOwnedWeapons();
    Write(reinterpret_cast<uintptr_t>(armsScene)+64,reinterpret_cast<uintptr_t>(hudScene));ApplyOwnedWeapons();
    assert(rebuilt.size()==5 && rebuilt.back()==hud);

    selected.id++;selected.paintKit=0;selected.statTrak=false;liveSelections[{0,42}]=selected;
    ApplyOwnedWeapons();assert(Read(weapon+6312,paint) && paint==0);
    assert(Read(item+528,attributes) && attributes.count==0);
    assert(backups.at(weapon).customAttributes==buffer);
    liveSelections.clear();ApplyOwnedWeapons();
    std::uint64_t restored=0;assert(Read(item+456,restored) && restored==123);
    assert(Read(weapon+6312,paint) && paint==42 && backups.empty());
    assert(Read(item+528,attributes) && attributes.count==0 && attributes.data==0);
    // Schema builds must resolve globals from a validated snapshot.
    auto snapshot=std::make_shared<runtime_offsets::Snapshot>();
    snapshot->build=build_compatibility::schemaLayoutBuild;
    snapshot->client=client;snapshot->engine=engine;
    snapshot->globals={{"dwBuildNumber",0x200},{"dwLocalPlayerPawn",0x100},{"dwEntityList",0x108}};
    Write(engine+build_compatibility::buildNumberOffset,snapshot->build);
    Write(engine+0x200,snapshot->build);
    Write(client+0x100,pawn);Write(client+0x108,list);
    std::atomic_store(&runtime_offsets::published,std::shared_ptr<const runtime_offsets::Snapshot>(snapshot));
    assert(!Supported());
    auto verified=std::make_shared<runtime_offsets::Snapshot>(*snapshot);verified->skinLayoutReady=true;
    std::atomic_store(&runtime_offsets::published,std::shared_ptr<const runtime_offsets::Snapshot>(verified));
    SkinBindings bindings;
    assert(ResolveBindings(bindings) && bindings.pawn==0x100 && bindings.list==0x108);
    std::atomic_store(&runtime_offsets::published,std::shared_ptr<const runtime_offsets::Snapshot>{});
    std::free(reinterpret_cast<void*>(buffer));
    VirtualFree(testClient,0,MEM_RELEASE);VirtualFree(testEngine,0,MEM_RELEASE);testClient=testEngine=nullptr;
    std::puts("PASS: item definitions, invalid values, coalesced live edits, knife definition preserved, fallback attributes, HUD label invalidation, automatic attribute/HUD recovery, vanilla and restoration");
}

