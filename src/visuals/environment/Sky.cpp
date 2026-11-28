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
uintptr_t matField=0,tintField=0,tintColourField=0;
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

void Apply(unsigned preset,float strength) {
    const Tint& tint=kTints[preset<kTintCount?preset:0];
    const auto colour=static_cast<uint32_t>(tint.r*255.f) |
        (static_cast<uint32_t>(tint.g*255.f)<<8) |
        (static_cast<uint32_t>(tint.b*255.f)<<16) | 0xff000000u;
    for(unsigned i=0;i<slotCount;++i) {
        const auto entity=slots[i].entity;
        if(material) local_memory::Write(entity+matField,&material,sizeof(material));
        local_memory::Write(entity+tintColourField,&colour,sizeof(colour));
        local_memory::Write(entity+tintField,&strength,sizeof(strength));
    }
}
}

namespace sky {
void Tick(bool enabled) {
    if(!enabled) {
        if(applied || slotCount) {Release(true);status="Skybox: off";}
        return;
    }
    const auto snapshot=runtime_offsets::Current();
    if(!snapshot || !snapshot->schemaLayout) {status="Skybox: waiting for schema layout";return;}
    matField=snapshot->OptionalField("C_EnvSky::m_hSkyMaterial");
    tintColourField=snapshot->OptionalField("C_EnvSky::m_vTintColor");
    tintField=snapshot->OptionalField("C_EnvSky::m_flTint");
    if(!matField || !tintColourField || !tintField) {status="Skybox: C_EnvSky fields unresolved";return;}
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
    }
    if(list!=listCache || !slotCount || GetTickCount64()>=refreshAt) Rescan(list,highestOffset);
    if(!slotCount) {status="Skybox: no env_sky entity";return;}
    Apply(arctic_menu::skyboxTintPreset,arctic_menu::skyboxTintStrength);
    applied=true;
    char text[96];
    std::snprintf(text,sizeof(text),"Skybox: %u entit%s%s",slotCount,slotCount==1?"y":"ies",
        material?"":" (tint only)");
    status=text;
}
void Stop() {Release(true);status="Skybox: off";}
const char* Status() {return status.c_str();}
}
