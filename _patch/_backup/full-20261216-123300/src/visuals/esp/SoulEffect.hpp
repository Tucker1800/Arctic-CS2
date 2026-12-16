#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include "src/aim/AimCore.hpp"

namespace arctic::souls {
struct ParticleApi {
    void (*initPath)(void* buffer, const char* path);
    void (*precache)(void* resource, void* buffer, const char* context);
    int* (*createEffect)(void* mgr, unsigned* handle, const char* path, int a,
                         std::size_t b, std::size_t c, std::size_t d, int e);
    bool (*setControlPoint)(void* mgr, unsigned handle, int cp, const void* value, int interp);
    bool (*setEntityBinding)(void* mgr, unsigned handle, int cp, uintptr_t entity, int a,
                             void* b, void* c, int d, std::size_t e);
};
void SetParticleApi(const ParticleApi& api);
struct Settings {
    bool enabled = false;
    bool dissolve = false;
    bool wisps = false;
    bool onlyMyKills = false;
    int   wispCount = 22;
    float wispLife = 1.9f;
    float wispRise = 48.0f;
    float wispSpread = 24.0f;
    float wispSize = 3.2f;
    float color[3] = { 0.62f, 0.78f, 1.00f };
    int   colorControlPoint = 2;
    int   particlePreset = 0;
    char  particlePath[160] = "particles/ambient_fx/ghost_player_whisps_ragdoll.vpcf";
};
extern Settings settings;
using WorldToScreen = std::function<bool(const aim_core::Vec3&, float&, float&)>;
void Init();
void Observe(uintptr_t pawn, int health, const aim_core::Vec3& origin,
             const aim_core::Vec3& velocity, bool killedByLocal);
void Render(const WorldToScreen& w2s);
void Reset();
const char* Status();
int PresetCount();
const char* PresetName(int index);
void SetParticlePreset(int index);

uintptr_t ParticleManagerCall();
void ProbeCreate(uintptr_t mgr, const char* path);
void ProbeRes(uintptr_t addr);
void ProbeVtScan(uintptr_t mgr);
void InstallParticleApi();
void DumpOffsetKeys();
void DumpParticleVtable();
void SetManagerOffsetOverride(uintptr_t clientRelativeOffset);



}