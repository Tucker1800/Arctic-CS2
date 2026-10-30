#include "Chams.hpp"
#include "ChamsPrimitives.hpp"
#include "ChamsOrdering.hpp"
#include "EspOverlay.hpp"
#include "base_menu.h"
#include "third_party/minhook/include/MinHook.h"
#include <atomic>
#include <mutex>
#include <string>
#include <vector>
#include <array>

// Adapter between the existing Windows host and the portable UI.
namespace {
using Generate=std::int64_t(__fastcall*)(void*,void*,void*,void*);
struct Kv3 {std::uint64_t metadata=0,payload=0;};
struct KvId {const char* name;std::uint64_t a,b;};
using SetType=Kv3*(__fastcall*)(Kv3*,unsigned,unsigned);
using DestroyKv=void(__fastcall*)(Kv3*,unsigned);
using LoadKv=bool(__cdecl*)(Kv3*,void*,const char*,const KvId*,const char*,unsigned);
using CreateMaterial=void*(__fastcall*)(void*,void*,const char*,void*,void*,char);
using Sort=void(__fastcall*)(void*,void*,void*,std::uint32_t);
Sort originalSort=nullptr;
void* sortAddress=nullptr;
bool generationReady=false;
std::atomic<unsigned long long> sortedLists{0},sortFailures{0};
chams::PassMaterials passMaterials;
Generate original=nullptr,originalGeneric=nullptr;
void* genericAddress=nullptr;
bool genericInstalled=false;
SetType setType=nullptr;
DestroyKv destroyKv=nullptr;
LoadKv loadKv=nullptr;
CreateMaterial createMaterial=nullptr;
void* hookAddress=nullptr;
bool installed=false;
std::atomic<bool> enabled{false};
std::atomic<unsigned long long> matched{0},changed{0},hiddenChanged{0},visibleChanged{0},emptyHidden{0};
std::mutex snapshotMutex;
base_ui::LiveChamsSettings settings;
base_ui::FirstPersonChamsSettings firstPerson;
std::array<uintptr_t,4> firstPersonMaterials{};
std::vector<esp_overlay::ChamsTarget> targets;
ULONGLONG sampledAt=0;
std::string status="Chams: off";
// Retain engine resource bindings until process exit: queued GPU/scene work can
// outlive our hooks. Never invoke engine resource destruction during DLL detach.
struct Material {uintptr_t binding=0,object=0;};
std::array<std::array<Material,2>,3> materials{};
std::array<std::array<bool,2>,3> attempted{};
uintptr_t activeVisible=0,activeHidden=0,activeVisibleBase=0,activeHiddenBase=0;
ULONGLONG retryAfter=0;

// Validates that the module at the given base address has the expected timestamp and image size. Returns the base address if valid, or 0 if invalid. This is used to ensure that we are hooking into the correct version of the game modules.
uintptr_t CheckedModule(const wchar_t* name,DWORD timestamp,DWORD imageSize) {
    const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(name));
    IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 nt{};
    if(!local_memory::Read(base,&dos,sizeof(dos)) || dos.e_magic!=IMAGE_DOS_SIGNATURE || dos.e_lfanew<0 || dos.e_lfanew>4096 ||
       !local_memory::Read(base+dos.e_lfanew,&nt,sizeof(nt)) || nt.Signature!=IMAGE_NT_SIGNATURE ||
       nt.FileHeader.TimeDateStamp!=timestamp || nt.OptionalHeader.SizeOfImage!=imageSize) return 0;
    return base;
}

// Checks if the given pointer points to an executable memory region. This is used to validate that function pointers we are hooking into are valid and executable.
bool Executable(uintptr_t p) {
    MEMORY_BASIC_INFORMATION info{};
    return p && VirtualQuery(reinterpret_cast<void*>(p),&info,sizeof(info)) && info.State==MEM_COMMIT &&
        !(info.Protect&(PAGE_GUARD|PAGE_NOACCESS)) && (info.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY));
}

// Resolves the addresses of the functions we need to hook into. This includes the scene system, material system, and tier0 functions. We validate that the modules have the expected timestamps and sizes, and that the function pointers are executable. If any of these checks fail, we return false and set the status message accordingly.
bool ResolveFunctions() {
    // Exact inspected module identities, not guessed offsets on arbitrary builds.
    const auto scene=CheckedModule(L"scenesystem.dll",0x6ae216f8,0x978000);
    const auto material=CheckedModule(L"materialsystem2.dll",0x6adbd6f4,0x186000);
    const auto tier=CheckedModule(L"tier0.dll",0x6ada3248,0x401000);
    if(!scene || !material || !tier) {status="Chams: unsupported scene/material modules";return false;}
    uintptr_t entry=0;
    if(!local_memory::Read(scene+0x5e5c90+0x20,&entry,sizeof(entry)) || entry!=scene+0x7d7c0) {
        status="Chams: animated-model entry validation failed";return false;
    }
    // Verified unique signature and 0x70 entry stride; research/chams-sort-abi.txt.
    constexpr unsigned char sortPrefix[]{0x45,0x85,0xc9,0x0f,0x84,0xb1,0x02,0x00,0x00,0x55,0x56,0x57,0x48,0x83,0xec,0x30};
    unsigned char actual[sizeof(sortPrefix)]{};
    if(!local_memory::Read(scene+0xed4c0,actual,sizeof(actual)) || std::memcmp(actual,sortPrefix,sizeof(actual))!=0 || !Executable(scene+0xed4c0)) {
        status="Chams: draw-sort entry validation failed";return false;
    }
    sortAddress=reinterpret_cast<void*>(scene+0xed4c0);
    uintptr_t generic=0;
    if(!local_memory::Read(scene+0x5e4668+0x20,&generic,sizeof(generic)) || generic!=scene+0x78170 || !Executable(generic)) {
        status="Chams: attachment entry validation failed";return false;
    }
    genericAddress=reinterpret_cast<void*>(generic);
    hookAddress=reinterpret_cast<void*>(entry);
    setType=reinterpret_cast<SetType>(tier+0x214f70);
    destroyKv=reinterpret_cast<DestroyKv>(tier+0x21b760);
    createMaterial=reinterpret_cast<CreateMaterial>(material+0x3ade0);
    loadKv=reinterpret_cast<LoadKv>(GetProcAddress(reinterpret_cast<HMODULE>(tier),"?LoadKV3@@YA_NPEAVKeyValues3@@PEAVCUtlString@@PEBDAEBUKV3ID_t@@2I@Z"));
    const bool valid=Executable(entry) && Executable(reinterpret_cast<uintptr_t>(setType)) &&
        Executable(reinterpret_cast<uintptr_t>(destroyKv)) && Executable(reinterpret_cast<uintptr_t>(createMaterial)) && loadKv;
    if(!valid) status="Chams: material API validation failed";
    return valid;
}
__declspec(noinline) bool CreateOne(const char* text,const char* name,Material* out) {
    Kv3 kv{};
    constexpr KvId id{"generic",0x41B818518343427Eull,0xB5F447C23C0CDF8Cull};
    bool typed=false,ok=false;
    __try {
        typed=setType(&kv,1,6)==&kv;
        if(typed && loadKv(&kv,nullptr,text,&id,nullptr,0)) {
            createMaterial(nullptr,&out->binding,name,&kv,nullptr,1);
            ok=local_memory::Read(out->binding,&out->object,sizeof(out->object)) && out->object;
        }
    } __except(local_memory::Filter(GetExceptionCode())) {ok=false;}
    if(typed) {
        __try {destroyKv(&kv,0);}
        __except(local_memory::Filter(GetExceptionCode())) {ok=false;}
    }
    return ok;
}

// Generates the material text for a given style and visibility. The material text is in KV3 format and specifies the shader, color tint, and other properties. The function returns the material text as a string.
std::string MaterialText(int style,bool hidden) {
    std::string text="<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d} format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->\n{\n";
    text+=style==1?"shader = \"csgo_unlitgeneric.vfx\"\n":style==2?"shader = \"csgo_complex.vfx\"\n":"shader = \"csgo_effects.vfx\"\n";
    text+=style==3?"g_vColorTint = [1.0, 1.0, 1.0, 0.0]\n":"g_vColorTint = [1.0, 1.0, 1.0, 1.0]\n";
    text+="F_PAINT_VERTEX_COLORS = 1\nF_RENDER_BACKFACES = 0\n";
    if(style==1) text+="g_flModelTintAmount = 1.0\ng_flOpacityScale = 1.0\n";
    text+=hidden?"F_DISABLE_Z_BUFFERING = 1\nF_DISABLE_Z_WRITE = 1\nF_IGNOREZ = 1\n":"F_DISABLE_Z_BUFFERING = 0\nF_IGNOREZ = 0\n";
    if(style!=3) text+="F_TRANSLUCENT = 1\nF_BLEND_MODE = 1\n";
    text+=style==3?"g_tColor = resource:\"materials/default/default_mask_tga_fde710a5.vtex\"\n":"g_tColor = resource:\"materials/dev/primary_white_color_tga_21186c76.vtex\"\n";
    text+="g_tNormal = resource:\"materials/default/default_normal_tga_7652cb.vtex\"\n";
    if(style==2) text+="g_flModelTintAmount = 1.0\ng_flOpacityScale = 1.0\ng_tAmbientOcclusion = resource:\"materials/default/default_mask_tga_fde710a5.vtex\"\ng_tTintMask = resource:\"materials/default/default_mask_tga_fde710a5.vtex\"\n";
    // Supplied Source 2 outline material: zero diffuse alpha, Fresnel rim and neutral masks.
    // Source 1 envmap min/max values cannot be copied directly into this shader.
    if(style==3) text+="F_ADDITIVE_BLEND = 1\nF_BLEND_MODE = 1\nF_TRANSLUCENT = 1\ng_flFresnelExponent = 0.75\ng_flFresnelFalloff = 1.0\ng_flFresnelMax = 0.0\ng_flFresnelMin = 1.0\ng_flColorBoost = 2.25\ng_flOpacityScale = 0.45\ng_flToolsVisCubemapReflectionRoughness = 1.0\ng_flBeginMixingRoughness = 1.0\ng_tMask1 = resource:\"materials/default/default_mask_tga_fde710a5.vtex\"\ng_tMask2 = resource:\"materials/default/default_mask_tga_fde710a5.vtex\"\ng_tMask3 = resource:\"materials/default/default_mask_tga_fde710a5.vtex\"\ng_tSceneDepth = resource:\"materials/default/default_mask_tga_fde710a5.vtex\"\n";
    return text+"}\n";
}

// Returns the material object for the given style and visibility. If the material has not been created yet, it will be created using the MaterialText function and stored in the materials array. The function returns the material object as a uintptr_t.
uintptr_t GetMaterial(int style,bool hidden) {
    auto& item=materials[style-1][hidden?1:0];
    auto& tried=attempted[style-1][hidden?1:0];
    if(!tried) {
        tried=true;
        const auto text=MaterialText(style,hidden);
        const auto name=std::string("materials/arctic/chams_14193_r9_")+std::to_string(style)+(hidden?"_hidden.vmat":"_visible.vmat");
        if(!CreateOne(text.c_str(),name.c_str(),&item)) item.object=0;
    }
    return item.object;
}

// Hooked function that intercepts the scene generation process. It checks if chams are enabled and if the current player is valid. If so, it applies the chams materials to the player's model based on the configuration settings. The function also tracks statistics about how many models were matched and changed.
void __fastcall OnSort(void* system,void* view,void* entries,std::uint32_t count) {
    originalSort(system,view,entries,count);
    if(!entries || count<2 || count>65536) return;
    chams::PassMaterials known;
    {std::lock_guard<std::mutex> lock(snapshotMutex);known=passMaterials;}
    // No thread-local objects: host worker threads outlive this DLL.
    try {
        std::vector<chams::Primitive> copy(count);
        const auto address=reinterpret_cast<uintptr_t>(entries);
        if(!local_memory::Read(address,copy.data(),copy.size()*sizeof(copy[0]))) {++sortFailures;return;}
        if(chams::OrderPasses(copy,known)) {
            if(local_memory::Write(address,copy.data(),copy.size()*sizeof(copy[0]))) ++sortedLists;
            else ++sortFailures;
        }
    } catch(const std::bad_alloc&) {++sortFailures;}
}

// Hooked function that intercepts the scene generation process. It checks if chams are enabled and if the current player is valid. If so, it applies the chams materials to the player's model based on the configuration settings. The function also tracks statistics about how many models were matched and changed.
int FirstPersonKind(std::uint32_t handle) {
    const auto client=reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll"));
    uintptr_t list=0,chunk=0,entity=0,identity=0,klass=0,info=0,name=0;
    const auto engine=reinterpret_cast<uintptr_t>(GetModuleHandleW(L"engine2.dll"));
    int build=0;if(!local_memory::Read(engine+7053352,&build,sizeof(build)) || build!=14193) return 0;
    const unsigned index=handle&0x7fff;
    if(!local_memory::Read(client+41020168,&list,8) || !list ||
       !local_memory::Read(list+16+8*(index>>9),&chunk,8) || !chunk ||
       !local_memory::Read(chunk+112*(index&511),&entity,8) || !entity ||
       !local_memory::Read(entity+16,&identity,8) || !identity ||
       !local_memory::Read(identity+8,&klass,8) || !klass ||
       !local_memory::Read(klass+0x58,&info,8) || !info ||
       !local_memory::Read(info+8,&name,8) || !name) return 0;
    char text[64]{};
    for(unsigned i=0;i<sizeof(text)-1;++i) {
        if(!local_memory::Read(name+i,text+i,1)) return 0;
        if(!text[i]) break;
    }
    if(std::strcmp(text,"C_EconWearable")==0) {
        std::uint32_t owner=0;uintptr_t local=0,ownerChunk=0,ownerEntity=0;
        if(local_memory::Read(entity+1312,&owner,4) && owner!=0xffffffffu &&
           local_memory::Read(client+39229640,&local,8) && local &&
           local_memory::Read(list+16+8*((owner&0x7fff)>>9),&ownerChunk,8) && ownerChunk &&
           local_memory::Read(ownerChunk+112*(owner&511),&ownerEntity,8) && ownerEntity==local) return 1;
    }
    return std::strcmp(text,"C_CS2HudModelArms")==0?1:std::strcmp(text,"C_CS2HudModelWeapon")==0?2:0;
}
std::int64_t ProcessGenerate(Generate original,bool playerPass,void* desc,void* scene,void* view,void* output) {
    if(!enabled.load(std::memory_order_acquire)) return original(desc,scene,view,output);
    std::uint32_t owner=0;
    if(!local_memory::Read(reinterpret_cast<uintptr_t>(scene)+0xc0,&owner,sizeof(owner))) return original(desc,scene,view,output);
    base_ui::FirstPersonChamsSettings personal;
    std::array<uintptr_t,4> personalMaterials;
    {std::lock_guard<std::mutex> lock(snapshotMutex);personal=firstPerson;personalMaterials=firstPersonMaterials;}
    if(personal.hands || personal.weapon) {
        const int kind=FirstPersonKind(owner);
        const int style=kind==1?personal.hands:kind==2?personal.weapon:0;
        if(style>0 && style<4 && personalMaterials[style]) {
            auto drawPersonal=[&](uintptr_t material) {
                chams::PrimitiveBuffer before{},after{};
                const bool valid=local_memory::Read(reinterpret_cast<uintptr_t>(output),&before,sizeof(before));
                const auto result=original(desc,scene,view,output);
                if(valid && local_memory::Read(reinterpret_cast<uintptr_t>(output),&after,sizeof(after)))
                    chams::ReplaceNew(after,before.Count(),reinterpret_cast<uintptr_t>(scene),material,kind==1?personal.handsColour:personal.weaponColour);
                return result;
            };
            if(style==3 && personalMaterials[1]) drawPersonal(personalMaterials[1]);
            return drawPersonal(personalMaterials[style]);
        }
    }
    if(!playerPass) return original(desc,scene,view,output);
    base_ui::LiveChamsSettings config;
    esp_overlay::ChamsTarget player{};
    uintptr_t visibleMat=0,hiddenMat=0,visibleBase=0,hiddenBase=0;
    {
        std::lock_guard<std::mutex> lock(snapshotMutex);
        if(GetTickCount64()-sampledAt<=250) {
            for(const auto& p:targets) if(p.handle==owner) {player=p;break;}
        }
        config=settings;visibleMat=activeVisible;hiddenMat=activeHidden;visibleBase=activeVisibleBase;hiddenBase=activeHiddenBase;
    }
    if(config.style<1 || config.style>3) return original(desc,scene,view,output);
    std::uint32_t current=0;int health=0;
    if(!player.pawn || !local_memory::Read(player.controller+2348,&current,sizeof(current)) || current!=owner ||
       !local_memory::Read(player.pawn+844,&health,sizeof(health)) || health<=0 || health>100)
        return original(desc,scene,view,output);
    ++matched;
    auto pass=[&](uintptr_t material,unsigned colour,bool hiddenPass) {
        chams::PrimitiveBuffer before{},after{};
        const bool valid=local_memory::Read(reinterpret_cast<uintptr_t>(output),&before,sizeof(before));
        const auto result=original(desc,scene,view,output);
        int replaced=0;
        if(material && valid && local_memory::Read(reinterpret_cast<uintptr_t>(output),&after,sizeof(after)))
            replaced=chams::ReplaceNew(after,before.Count(),reinterpret_cast<uintptr_t>(scene),material,colour);
        changed+=replaced;
        if(hiddenPass) {hiddenChanged+=replaced;if(!replaced) ++emptyHidden;}
        else visibleChanged+=replaced;
        return result;
    };
    if(config.style==3) {
        if(config.behindWalls && hiddenMat) {pass(hiddenBase,config.hiddenColour,true);pass(hiddenMat,config.hiddenGlowColour,true);}
        const auto result=pass(config.visible?visibleBase:0,config.visibleColour,false);
        if(config.visible && visibleMat) return pass(visibleMat,config.visibleGlowColour,false);
        return result;
    }
    if(config.behindWalls && hiddenMat) pass(hiddenMat,config.hiddenColour,true);
    // Always retain a depth-tested foreground pass. With visible disabled the
    // original material covers visible pixels from the hidden-colour pass.
    return pass(config.visible?visibleMat:0,config.visibleColour,false);
 }
std::int64_t __fastcall OnGenerate(void* desc,void* scene,void* view,void* output) {return ProcessGenerate(original,true,desc,scene,view,output);}
std::int64_t __fastcall OnGeneric(void* desc,void* scene,void* view,void* output) {return ProcessGenerate(originalGeneric,false,desc,scene,view,output);}
}

// Live ESP and Chams settings: used to update the preview in real time as the user adjusts the settings in the menu. The GetLiveEspSettings() and GetLiveChamsSettings() functions return the current settings, which are used to render the preview.
namespace chams {
void Update() {

    // If the hooks are installed but the scene generation hook is not ready, we clear the state and set the status message to indicate that a restart is required. This can happen if the game has been updated or if the hooks were not installed correctly.
    if(installed && !generationReady) {Clear();status="Chams: scene hook enable failed; restart required";return;}
    const auto personal=base_ui::GetFirstPersonChamsSettings();
    const bool personalOn=(personal.hands>0 && personal.hands<4) || (personal.weapon>0 && personal.weapon<4);
    const auto config=base_ui::GetLiveChamsSettings();
    const bool playerOn=config.style>=1 && config.style<=3 && (config.visible || config.behindWalls);
    if(!playerOn && !personalOn) {Clear();status="Chams: off";return;}
    std::vector<esp_overlay::ChamsTarget> next;
    if(!esp_overlay::ChamsTargets(next) && !personalOn) {Clear();status="Chams: waiting for supported game/player data";return;}
    if(!installed) {
        if(GetTickCount64()<retryAfter) return;
        retryAfter=GetTickCount64()+3000;
        if(!ResolveFunctions()) return;
        if(MH_CreateHook(hookAddress,reinterpret_cast<void*>(OnGenerate),reinterpret_cast<void**>(&original))!=MH_OK) {
            status="Chams: scene hook setup failed";return;
        }
        if(MH_CreateHook(sortAddress,reinterpret_cast<void*>(OnSort),reinterpret_cast<void**>(&originalSort))!=MH_OK) {
            MH_RemoveHook(hookAddress);status="Chams: sort hook setup failed";return;
        }
        if(MH_EnableHook(sortAddress)!=MH_OK) {
            MH_RemoveHook(sortAddress);MH_RemoveHook(hookAddress);status="Chams: sort hook enable failed";return;
        }
        // Track partial installation so shutdown disconnects every installed callback.
        installed=true;
        generationReady=MH_EnableHook(hookAddress)==MH_OK;
        if(generationReady) {
            if(MH_CreateHook(genericAddress,reinterpret_cast<void*>(OnGeneric),reinterpret_cast<void**>(&originalGeneric))==MH_OK) {
                genericInstalled=true;
                generationReady=MH_EnableHook(genericAddress)==MH_OK;
            } else generationReady=false;
        }
        if(!generationReady) {status="Chams: scene hook enable failed; restart required";return;}
    }
    const uintptr_t vis=playerOn && config.visible?GetMaterial(config.style,false):0;
    const uintptr_t hidden=playerOn && config.behindWalls?GetMaterial(config.style,true):0;
    // If the materials could not be created, we clear the state and set the status message to indicate that a restart is required. This can happen if the material system is not available or if the material creation failed for some reason.
    // Flat and the Glow model layer deliberately share the exact same solid material.
    const uintptr_t visBase=config.style==3 && config.visible?GetMaterial(1,false):0;
    const uintptr_t hidBase=config.style==3 && config.behindWalls?GetMaterial(1,true):0;
    if(config.style==3 && ((config.visible && !visBase) || (config.behindWalls && !hidBase))) {Clear();status="Chams: model material creation failed";return;}
    if(playerOn && ((config.visible && !vis) || (config.behindWalls && !hidden))) {Clear();status="Chams: material creation failed (restart to retry)";return;}
    std::array<uintptr_t,4> personalMaterials{};
    if(personal.hands==3 || personal.weapon==3) {
        personalMaterials[1]=GetMaterial(1,false);
        if(!personalMaterials[1]) {Clear();status="PLAYER CHAMS: base material unavailable";return;}
    }
    for(int style=1;style<=3;++style) if(personal.hands==style || personal.weapon==style) {
        personalMaterials[style]=GetMaterial(style,false);
        if(!personalMaterials[style]) {Clear();status="PLAYER CHAMS: material unavailable";return;}
    }
    {
        std::lock_guard<std::mutex> lock(snapshotMutex);
        firstPerson=personal;firstPersonMaterials=personalMaterials;
        for(int i=0;i<3;++i) {passMaterials.visible[i]=materials[i][0].object;passMaterials.hidden[i]=materials[i][1].object;}
        settings=config;targets=std::move(next);sampledAt=GetTickCount64();activeVisible=vis;activeHidden=hidden;activeVisibleBase=visBase;activeHiddenBase=hidBase;
    }
    enabled.store(true,std::memory_order_release);
    status="Chams: active (independent of ESP range) | targets: "+std::to_string(targets.size())+
        "\nVisible primitives: "+std::to_string(visibleChanged.load())+" | hidden primitives: "+std::to_string(hiddenChanged.load())+
        "\nEmpty hidden calls: "+std::to_string(emptyHidden.load())+" | reordered lists: "+std::to_string(sortedLists.load())+" | sort failures: "+std::to_string(sortFailures.load());
}

// Clears the chams state and disables the hooks. This function is called when the chams are turned off or when the game is shutting down. It retains the materials for queued draws, but stops applying them to new draws.
void Clear(){enabled=false;std::lock_guard<std::mutex> lock(snapshotMutex);targets.clear();sampledAt=0;}
bool Stop(){
    Clear();if(!installed) return true;
    const auto generic=genericInstalled?MH_DisableHook(genericAddress):MH_OK;
    const auto scene=MH_DisableHook(hookAddress),sort=MH_DisableHook(sortAddress);
    return (generic==MH_OK || generic==MH_ERROR_DISABLED) && (scene==MH_OK || scene==MH_ERROR_DISABLED) && (sort==MH_OK || sort==MH_ERROR_DISABLED);
}
const char* Status(){return status.c_str();}
}
