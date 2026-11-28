#include "src/visuals/environment/Sky.hpp"
#include "src/memory/LocalMemory.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "src/menu/Menu_State.hpp"
#include "src/visuals/chams/Chams.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace {
// Entity list layout mirrors EspOverlay: chunked array with a 0x70 entry stride.
constexpr uintptr_t kEntityStride = 112;
constexpr uintptr_t kIdentity = 16;
constexpr uintptr_t kDesignerName = 32;
constexpr unsigned kMaxSlots = 16;
constexpr unsigned kScanFloor = 4096;

struct Slot {uintptr_t entity=0;unsigned index=0;uintptr_t original=0;};

Slot slots[kMaxSlots];
unsigned slotCount=0;
uintptr_t listCache=0;
ULONGLONG refreshAt=0;
uintptr_t material=0;
ULONGLONG materialRetryAt=0;
unsigned materialAttempts=0;
uintptr_t matField=0,tintField=0,tintColourField=0,lightField=0,disabledField=0;
static unsigned sortHit=0;
uintptr_t ourObject=0,savedObject=0,savedBinding=0;
bool applied=false;
std::string status="Skybox: off";

// Sky material: a white base so the entity tint controls the colour. sky.vfx is the
// shader the game's own env_sky materials use, so the dome projection stays intact.
constexpr char kMaterialText[]=
    "<!-- kv3 encoding:text:version{e21c7f3c-8a33-41c5-9977-a76d3a32aa0d} format:generic:version{7412167c-06e9-4698-aff2-e63eb59037e7} -->\n"
    "{\n"
    "    shader = \"sky.vfx\"\n"
    "    g_vColorTint = [1.0, 1.0, 1.0, 1.0]\n"
    "    g_tSkyTexture = resource:\"materials/dev/primary_white_color_tga_21186c76.vtex\"\n"
    "    g_tColor = resource:\"materials/dev/primary_white_color_tga_21186c76.vtex\"\n"
    "}\n";

// Preset sky colours, resolved to the entity tint on every write.
struct Tint {const char* name;float r,g,b;};
constexpr Tint kTints[]={
    {"Blue",0.20f,0.46f,1.00f},{"Red",1.00f,0.22f,0.22f},{"Green",0.26f,1.00f,0.36f},
    {"Purple",0.62f,0.30f,1.00f},{"Orange",1.00f,0.56f,0.16f},{"Cyan",0.20f,0.94f,1.00f},
    {"Pink",1.00f,0.40f,0.76f},{"White",1.00f,1.00f,1.00f},
};
constexpr unsigned kTintCount=sizeof(kTints)/sizeof(kTints[0]);

uintptr_t resolve(uintptr_t list,unsigned index) {
    index&=0x7fff;
    uintptr_t chunk=0,entity=0;
    if(!local_memory::Read(list+16+8*(index>>9),&chunk,sizeof(chunk)) || !chunk) return 0;
    if(!local_memory::Read(chunk+kEntityStride*(index&511),&entity,sizeof(entity))) return 0;
    return entity;
}
bool designerName(uintptr_t entity,char(&name)[64]) {
    uintptr_t identity=0,address=0;
    if(!local_memory::Read(entity+kIdentity,&identity,sizeof(identity)) || !identity ||
       !local_memory::Read(identity+kDesignerName,&address,sizeof(address)) || !address ||
       !local_memory::Read(address,name,sizeof(name))) return false;
    name[63]=0;
    return true;
}

// Restores the saved material handle on every tracked entity and forgets them.
void Release(bool restore) {
    if(restore && matField) for(unsigned i=0;i<slotCount;++i)
        if(slots[i].entity && slots[i].original)
            local_memory::Write(slots[i].entity+matField,&slots[i].original,sizeof(slots[i].original));
    if(restore && savedBinding && savedObject) local_memory::Write(savedBinding,&savedObject,sizeof(savedObject));
    savedBinding=0;savedObject=0;ourObject=0;
    slotCount=0;listCache=0;refreshAt=0;applied=false;
}

// Collects env_sky entities and their current material. Only re-runs on a new list,
// on a lost set, or when the refresh deadline expires.
void Rescan(uintptr_t list,uintptr_t highestOffset) {
    slotCount=0;
    unsigned highest=0;
    if(highestOffset) local_memory::Read(list+highestOffset,&highest,sizeof(highest));
    if(highest<1 || highest>32767) highest=0;
    highest=std::max(highest,kScanFloor);
    char name[64]{};
    for(unsigned i=1;i<=highest && slotCount<kMaxSlots;++i) {
        const auto entity=resolve(list,i);
        if(!entity || !designerName(entity,name) || std::strcmp(name,"env_sky")!=0) continue;
        uintptr_t original=0;
        if(!local_memory::Read(entity+matField,&original,sizeof(original))) continue;
        slots[slotCount].entity=entity;
        slots[slotCount].index=i;
        slots[slotCount].original=original;
        ++slotCount;
    }
    listCache=list;
    refreshAt=GetTickCount64()+2000;
}

unsigned Apply(unsigned preset,float strength) {
    const Tint& tint=kTints[preset<kTintCount?preset:0];
    const auto colour=static_cast<uint32_t>(tint.r*255.f) |
        (static_cast<uint32_t>(tint.g*255.f)<<8) |
        (static_cast<uint32_t>(tint.b*255.f)<<16) | 0xff000000u;
    unsigned wrote=0;
    for(unsigned i=0;i<slotCount;++i) {
        const auto entity=slots[i].entity;
        if(material && local_memory::Write(entity+matField,&material,sizeof(material))) ++wrote;
        if(material && lightField) local_memory::Write(entity+lightField,&material,sizeof(material));
        if(slots[i].original && ourObject) {
            if(!savedBinding) {savedBinding=slots[i].original;local_memory::Read(savedBinding,&savedObject,sizeof(savedObject));}
            local_memory::Write(slots[i].original,&ourObject,sizeof(ourObject));
        }
        local_memory::Write(entity+tintColourField,&colour,sizeof(colour));
        if(tintField) local_memory::Write(entity+tintField,&strength,sizeof(strength));
        if(disabledField){const unsigned char flag=static_cast<unsigned char>(GetTickCount64()&1);local_memory::Write(entity+disabledField,&flag,1);}
    }
    return wrote;
}
}

namespace sky {
void Tick(bool enabled) {
    if(!enabled) {
        if(applied || slotCount) {Release(true);status="Skybox: off";}
        return;
    }
    const auto snapshot=runtime_offsets::Current();
    if(!snapshot) {status="Skybox: no snapshot: "+runtime_offsets::Status();return;}
    matField=snapshot->OptionalField("C_EnvSky::m_hSkyMaterial");
    tintColourField=snapshot->OptionalField("C_EnvSky::m_vSkyTint");
    if(!tintColourField) tintColourField=snapshot->OptionalField("C_EnvSky::m_vTintColor");
    tintField=snapshot->OptionalField("C_EnvSky::m_flBrightnessScale");
    if(!tintField) tintField=snapshot->OptionalField("C_EnvSky::m_flTint");
    lightField=snapshot->OptionalField("C_EnvSky::m_hSkyMaterialLightingOnly");
    disabledField=snapshot->OptionalField("C_EnvSky::m_bStartDisabled");
    if(!matField || !tintColourField) {status="Skybox: C_EnvSky fields unresolved";return;}
    if(!snapshot->globals.count("dwEntityList")) {status="Skybox: entity list offset missing";return;}
    const auto highestOffset=snapshot->globals.count("dwGameEntitySystem_highestEntityIndex")
        ? snapshot->Global("dwGameEntitySystem_highestEntityIndex") : uintptr_t(0);
    uintptr_t list=0;
    if(!local_memory::Read(snapshot->client+snapshot->Global("dwEntityList"),&list,sizeof(list)) || !list) {
        status="Skybox: entity list not ready";Release(false);return;
    }
    if(!material && materialAttempts<5 && GetTickCount64()>=materialRetryAt) {
        materialRetryAt=GetTickCount64()+3000;
        ++materialAttempts;
        if(!chams::CreateSkyMaterial(kMaterialText,"materials/arctic/sky_white.vmat",material) || !material)
            status="Skybox: material creation failed";
        else local_memory::Read(material,&ourObject,sizeof(ourObject));
    }
    if(list!=listCache || !slotCount || GetTickCount64()>=refreshAt) Rescan(list,highestOffset);
    if(!slotCount) {status="Skybox: no env_sky entity";return;}
    if(material && !ourObject) local_memory::Read(material,&ourObject,sizeof(ourObject));
    const unsigned wrote=Apply(arctic_menu::skyboxTintPreset,arctic_menu::skyboxTintStrength);
    applied=true;
    unsigned withOrig=0;unsigned char d0=0;
    if(disabledField && slots[0].entity) local_memory::Read(slots[0].entity+disabledField,&d0,1);
    for(unsigned i=0;i<slotCount;++i) if(slots[i].original) ++withOrig;
    char text[128];
    std::snprintf(text,sizeof(text),"Skybox: %u e w=%u mat=%d orig=%u oo=%llx d0=%u sm=%u",slotCount,wrote,material?1:0,withOrig,(unsigned long long)ourObject,d0,sortHit);
    status=text;
    if(!material) status+=" | no material: "+std::string(chams::Status());
    uintptr_t back=0;
    if(slots[0].entity) local_memory::Read(slots[0].entity+matField,&back,sizeof(back));
    status+=(back==material&&material)?" rb=ok":" rb=stale";
}
void Stop() {Release(true);status="Skybox: off";}
const char* Status() {return status.c_str();}
uintptr_t SourceObject() {return savedObject;}
uintptr_t ReplacementObject() {return ourObject;}
uintptr_t SourceBinding() {return savedBinding;}
uintptr_t ReplacementBinding() {return material;}
void NoteSort(unsigned matched) {sortHit=matched;}
}
