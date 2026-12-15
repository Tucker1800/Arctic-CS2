extern "C" void ArcticRegisterHook(void* target, void* trampoline); // shim registry
extern "C" void ArcticRegisterHook(void* target, void* trampoline); // shim registry
#include "src/runtime/ModuleNames.h"
#include "src/visuals/chams/Chams.hpp"
#include "src/visuals/environment/Sky.hpp"
#include "src/visuals/chams/ChamsMaterials.hpp"
#include "src/runtime/PreviewRender.hpp"
extern "C" void WINAPI ArcticDiagStr(const char* text);
#include "src/visuals/chams/ChamsPrimitives.hpp"
#include "src/visuals/chams/ChamsOrdering.hpp"
#include "src/runtime/DiagnosticMode.hpp"
#include "src/runtime/Performance.hpp"
#include "src/visuals/esp/EspOverlay.hpp"
#include "src/menu/Base_Menu.h"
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
Generate original=nullptr;
SetType setType=nullptr;
DestroyKv destroyKv=nullptr;
LoadKv loadKv=nullptr;
CreateMaterial createMaterial=nullptr;
void* hookAddress=nullptr;
void* loopAddress=nullptr;
using Loop=void(__fastcall*)(void*,void*,void*,void*);
Loop originalLoop=nullptr;
thread_local bool inPreviewPass=false;
bool installed=false;
std::atomic<bool> enabled{false};
std::atomic<unsigned long long> matched{0},changed{0},hiddenChanged{0},visibleChanged{0},emptyHidden{0};
std::mutex snapshotMutex;
base_ui::LiveChamsSettings settings;
std::vector<esp_overlay::ChamsTarget> targets;
ULONGLONG sampledAt=0;
std::string status="Chams: off";
// Retain engine resource bindings until process exit: queued GPU/scene work can
// outlive our hooks. Never invoke engine resource destruction during DLL detach.
struct Material {uintptr_t binding=0,object=0;};
std::array<std::array<Material,2>,chams_presets::Count> materials{};
std::array<std::array<bool,2>,chams_presets::Count> attempted{};
uintptr_t activeVisible=0,activeHidden=0,activeVisibleBase=0,activeHiddenBase=0;
ULONGLONG retryAfter=0;

// Validates that the module at the given base address has the expected timestamp and image size. Returns the base address if valid, or 0 if invalid. This is used to ensure that we are hooking into the correct version of the game modules.
uintptr_t CheckedModule(const wchar_t* name,DWORD timestamp,DWORD imageSize,DWORD alternateTimestamp=0) {
    const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(name));
    IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 nt{};
    if(!local_memory::Read(base,&dos,sizeof(dos)) || dos.e_magic!=IMAGE_DOS_SIGNATURE || dos.e_lfanew<0 || dos.e_lfanew>4096 ||
       !local_memory::Read(base+dos.e_lfanew,&nt,sizeof(nt)) || nt.Signature!=IMAGE_NT_SIGNATURE ||
       (nt.FileHeader.TimeDateStamp!=timestamp && nt.FileHeader.TimeDateStamp!=alternateTimestamp) || nt.OptionalHeader.SizeOfImage!=imageSize) return 0;
    return base;
}
void cdiag(const char*) {} // File diagnostics disabled.

// Checks if the given pointer points to an executable memory region. This is used to validate that function pointers we are hooking into are valid and executable.
bool Executable(uintptr_t p) {
    MEMORY_BASIC_INFORMATION info{};
    return p && VirtualQuery(reinterpret_cast<void*>(p),&info,sizeof(info)) && info.State==MEM_COMMIT &&
        !(info.Protect&(PAGE_GUARD|PAGE_NOACCESS)) && (info.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY));
}

// Resolves the addresses of the functions we need to hook into. This includes the scene system, material system, and tier0 functions. We validate that the modules have the expected timestamps and sizes, and that the function pointers are executable. If any of these checks fail, we return false and set the status message accordingly.
bool ResolveFunctions() {
    // Keep the scene and material bindings paired with the matching tier0 build.
    const auto novemberScene=CheckedModule(L"scenesystem.dll",0x6b04a8d8,0x978000,0x6afcfdfc);
    const auto updatedScene=novemberScene ? novemberScene : CheckedModule(L"scenesystem.dll",0x6af4a5b1,0x978000);
    const bool updated=updatedScene!=0;
    const auto scene=updated ? updatedScene : CheckedModule(L"scenesystem.dll",0x6ae216f8,0x978000,0x6ae91e9d);
    const auto material=novemberScene ? CheckedModule(L"materialsystem2.dll",0x6afcfdd8,0x186000)
        : updated ? CheckedModule(L"materialsystem2.dll",0x6af4a4ac,0x186000)
        : CheckedModule(L"materialsystem2.dll",0x6adbd6f4,0x186000,0x6ae91d7a);
    const auto tier=updated ? CheckedModule(arctic::names::Tier0Dll(),0x6af4a3e4,0x401000)
        : CheckedModule(arctic::names::Tier0Dll(),0x6ada3248,0x401000,0x6ae91cdb);
    {
        auto raw=[&](const wchar_t* n,DWORD& ts,DWORD& sz){ts=sz=0;const auto b=reinterpret_cast<uintptr_t>(GetModuleHandleW(n));IMAGE_DOS_HEADER d{};IMAGE_NT_HEADERS64 t{};if(!b||!local_memory::Read(b,&d,sizeof(d))||d.e_lfanew<0||!local_memory::Read(b+d.e_lfanew,&t,sizeof(t)))return;ts=t.FileHeader.TimeDateStamp;sz=t.OptionalHeader.SizeOfImage;};
        DWORD a=0,b2=0,c=0,d2=0,e=0,f=0;
        raw(L"scenesystem.dll",a,b2);raw(L"materialsystem2.dll",c,d2);raw(arctic::names::Tier0Dll(),e,f);
        char mbuf[256];wsprintfA(mbuf,"chamsmods scene=%08lx/%lx mat=%08lx/%lx tier=%08lx/%lx\n",a,b2,c,d2,e,f);cdiag(mbuf);
    }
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
    loopAddress=reinterpret_cast<void*>(scene+0xf3b10);
    hookAddress=reinterpret_cast<void*>(entry);
    setType=reinterpret_cast<SetType>(tier+(updated ? 0x2150b0 : 0x214f70));
    destroyKv=reinterpret_cast<DestroyKv>(tier+(updated ? 0x21b8a0 : 0x21b760));
    createMaterial=reinterpret_cast<CreateMaterial>(material+(updated ? 0x3af00 : 0x3ade0));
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
    if(style>=4)return chams_presets::Source(style,hidden);
    std::string text="<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d} format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->\n{\n";
    text+=style==1?"shader = \"csgo_unlitgeneric.vfx\"\n":"shader = \"csgo_effects.vfx\"\n";
    text+=style==3?"g_vColorTint = [1.0, 1.0, 1.0, 0.0]\n":"g_vColorTint = [1.0, 1.0, 1.0, 1.0]\n";
    text+="F_PAINT_VERTEX_COLORS = 1\nF_RENDER_BACKFACES = 0\n";
    if(style==1) text+="g_flModelTintAmount = 1.0\ng_flOpacityScale = 1.0\n";
    text+=hidden?"F_DISABLE_Z_BUFFERING = 1\nF_DISABLE_Z_WRITE = 1\nF_IGNOREZ = 1\n":"F_DISABLE_Z_BUFFERING = 0\nF_IGNOREZ = 0\n";
    if(style!=3) text+="F_TRANSLUCENT = 1\nF_BLEND_MODE = 1\n";
    text+=style==3?"g_tColor = resource:\"materials/default/default_mask_tga_fde710a5.vtex\"\n":"g_tColor = resource:\"materials/dev/primary_white_color_tga_21186c76.vtex\"\n";
    text+="g_tNormal = resource:\"materials/default/default_normal_tga_7652cb.vtex\"\n";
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
// Swaps the map sky material for ours in the draw list, so the dome uses it
// without the entity being re-read.
void ApplySkyMaterials(void* entries,std::uint32_t count) {
    const uintptr_t source=sky::SourceObject(),target=sky::ReplacementObject();
    const uintptr_t sourceB=sky::SourceBinding(),targetB=sky::ReplacementBinding();
    if(!entries || !count || count>65536) return;
    if((!source || !target) && (!sourceB || !targetB)) return;
    std::vector<chams::Primitive> copy(count);
    const auto address=reinterpret_cast<uintptr_t>(entries);
    if(!local_memory::Read(address,copy.data(),copy.size()*sizeof(copy[0]))) return;
    bool changed=false;unsigned matched=0;
    for(auto& p:copy) {
        if(source && target && (p.material==source || p.materialCopy==source)) {p.material=target;p.materialCopy=target;changed=true;++matched;}
        else if(sourceB && targetB && p.material==sourceB) {p.material=targetB;p.materialCopy=targetB;changed=true;++matched;}
    }
    sky::NoteSort(matched);
    if(!matched && !copy.empty()) {
        char skyBuf[192];unsigned seen=0;
        for(auto& p:copy) {
            if(!p.material || seen>=5) continue;
            wsprintfA(skyBuf,"skysort m=%p src=%p srcB=%p\n",(void*)p.material,(void*)source,(void*)sourceB);
            cdiag(skyBuf);++seen;
        }
        wsprintfA(skyBuf,"skysort count=%u src=%p\n",count,(void*)source);cdiag(skyBuf);
    }
    if(changed) local_memory::Write(address,copy.data(),copy.size()*sizeof(copy[0]));
}

void __fastcall OnSort(void* system,void* view,void* entries,std::uint32_t count) {
    originalSort(system,view,entries,count);
    if(runtime_diagnostics::Bypassed() || !entries) return;
    ApplySkyMaterials(entries,count);
    if(!enabled.load(std::memory_order_acquire)) return;
    chams::PassMaterials known;
    {
        std::lock_guard<std::mutex> lock(snapshotMutex);
        if(!chams::ShouldProcessSort(enabled.load(),settings.behindWalls,
            GetTickCount64()-sampledAt<=250,!targets.empty(),count))return;
        known=passMaterials;
    }
    if(!known.HasHidden())return;
    runtime_perf::Scope sortTimer(runtime_perf::ChamsSort);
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
void __fastcall OnLoop(void* a,void* b,void* c,void* d) {
    { static unsigned n=0; if((++n%120)==0) ArcticDiagStr("loop: enter"); }
    originalLoop(a,b,c,d);
    if(!preview_render::Active()||inPreviewPass) return;
    if(!preview_render::BeginPass()) { ArcticDiagStr("loop: beginpass fail"); return; }
    { static unsigned m=0; if((++m%120)==0) ArcticDiagStr("loop: pass"); }
    inPreviewPass=true;
    originalLoop(a,b,c,d);
    inPreviewPass=false;
    preview_render::EndPass();
}
std::int64_t __fastcall OnGenerate(void* desc,void* scene,void* view,void* output) {
    if(runtime_diagnostics::Bypassed())return original(desc,scene,view,output);
    if(!enabled.load(std::memory_order_acquire)) return original(desc,scene,view,output);
    std::uint32_t owner=0;
    if(!local_memory::Read(reinterpret_cast<uintptr_t>(scene)+0xc0,&owner,sizeof(owner))) return original(desc,scene,view,output);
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
    if(!chams_presets::IsEnabledStyle(config.style)) return original(desc,scene,view,output);
    std::uint32_t current=0;int health=0;
    if(!player.pawn || !local_memory::Read(player.controller+2348,&current,sizeof(current)) || current!=owner ||
       !local_memory::Read(player.pawn+844,&health,sizeof(health)) || health<=0 || health>100)
        return original(desc,scene,view,output);
    ++matched;
    const bool previewPass = preview_render::Active() && preview_render::BeginPass();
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
    const auto generated = pass(config.visible?visibleMat:0,config.visibleColour,false);
    if(previewPass) { inPreviewPass=false; preview_render::EndPass(); }
    return generated;
 }
}

// Live ESP and Chams settings: used to update the preview in real time as the user adjusts the settings in the menu. The GetLiveEspSettings() and GetLiveChamsSettings() functions return the current settings, which are used to render the preview.
namespace chams {
void Update() {

    // If the hooks are installed but the scene generation hook is not ready, we clear the state and set the status message to indicate that a restart is required. This can happen if the game has been updated or if the hooks were not installed correctly.
    if(installed && !generationReady) {Clear();status="Chams: scene hook enable failed; restart required";return;}
    const auto config=base_ui::GetLiveChamsSettings();
    const bool playerOn=chams_presets::IsEnabledStyle(config.style) && (config.visible || config.behindWalls);
    if(!playerOn) {Clear();status=std::string("Chams: off style=")+std::to_string(config.style)+" vis="+std::to_string(config.visible)+" hid="+std::to_string(config.behindWalls);return;}
    std::vector<esp_overlay::ChamsTarget> next;
    if(!esp_overlay::ChamsTargets(next)) {Clear();status=std::string("Chams: waiting style=")+std::to_string(config.style)+" vis="+std::to_string(config.visible)+" hid="+std::to_string(config.behindWalls);return;}
    if(!installed) {
        if(GetTickCount64()<retryAfter) return;
        retryAfter=GetTickCount64()+3000;
        if(!ResolveFunctions()) return;
        ArcticRegisterHook(hookAddress, reinterpret_cast<void*>(original));
        if(MH_CreateHook(hookAddress,reinterpret_cast<void*>(OnGenerate),reinterpret_cast<void**>(&original))!=MH_OK) {
            status="Chams: scene hook setup failed";return;
        }
        ArcticRegisterHook(hookAddress, reinterpret_cast<void*>(original));
        if(MH_CreateHook(loopAddress,reinterpret_cast<void*>(OnLoop),reinterpret_cast<void**>(&originalLoop))!=MH_OK) {
            MH_RemoveHook(hookAddress);MH_RemoveHook(sortAddress);status="Chams: loop hook setup failed";return;
        }
        ArcticRegisterHook(loopAddress, reinterpret_cast<void*>(originalLoop));
        if(MH_EnableHook(loopAddress)!=MH_OK) {
            MH_RemoveHook(hookAddress);MH_RemoveHook(sortAddress);MH_RemoveHook(loopAddress);
            status="Chams: loop hook enable failed";return;
        }
        ArcticRegisterHook(sortAddress, reinterpret_cast<void*>(originalSort));
        if(MH_CreateHook(sortAddress,reinterpret_cast<void*>(OnSort),reinterpret_cast<void**>(&originalSort))!=MH_OK) {
            MH_RemoveHook(hookAddress);status="Chams: sort hook setup failed";return;
        }
        if(MH_CreateHook(loopAddress,reinterpret_cast<void*>(OnLoop),reinterpret_cast<void**>(&originalLoop))!=MH_OK) {
            MH_RemoveHook(hookAddress);MH_RemoveHook(sortAddress);status="Chams: loop hook setup failed";return;
        }
        ArcticRegisterHook(loopAddress, reinterpret_cast<void*>(originalLoop));
        if(MH_EnableHook(loopAddress)!=MH_OK) {
            MH_RemoveHook(hookAddress);MH_RemoveHook(sortAddress);MH_RemoveHook(loopAddress);
            status="Chams: loop hook enable failed";return;
        }
        ArcticRegisterHook(sortAddress, reinterpret_cast<void*>(originalSort));
        if(MH_EnableHook(sortAddress)!=MH_OK) {
            MH_RemoveHook(sortAddress);MH_RemoveHook(hookAddress);status="Chams: sort hook enable failed";return;
        }
        // Track partial installation so shutdown disconnects every installed callback.
        installed=true;
        generationReady=MH_EnableHook(hookAddress)==MH_OK;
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
    {
        std::lock_guard<std::mutex> lock(snapshotMutex);
        for(int i=0;i<chams_presets::Count;++i) {passMaterials.visible[i]=materials[i][0].object;passMaterials.hidden[i]=materials[i][1].object;}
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
    const auto scene=MH_DisableHook(hookAddress),sort=MH_DisableHook(sortAddress);
    const bool ok=(scene==MH_OK || scene==MH_ERROR_DISABLED) && (sort==MH_OK || sort==MH_ERROR_DISABLED);
    // Remove, not just disable: MH_Uninitialize frees the trampolines and the
    // image unloads, so a leftover created hook points into freed memory.
    if(ok) {MH_RemoveHook(hookAddress);MH_RemoveHook(sortAddress);hookAddress=nullptr;sortAddress=nullptr;installed=false;generationReady=false;}
    return ok;
}
const char* Status(){return status.c_str();}
}


namespace chams {
// Creates a material from raw KV3 text and hands back its resource handle so callers
// outside this adapter can assign it (env_sky.m_hSkyMaterial). Retained for process
// lifetime like the chams materials, since queued scene work can outlive us.
bool CreateSkyMaterial(const char* text,const char* name,uintptr_t& handle) {
    handle=0;
    if(!loadKv || !createMaterial || !setType || !destroyKv)
        if(!ResolveFunctions()) return false;
    Material item{};
    if(!CreateOne(text,name,&item)) return false;
    handle=item.binding;
    return handle!=0;
}
}
