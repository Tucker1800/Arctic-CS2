#include "SoulEffect.hpp"
#include "src/memory/LocalMemory.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace arctic::souls {

Settings settings;

namespace {

// ===========================================================================
// ADAPT (1/3) - signature + global resolution.
// The five functions and two globals come straight from the reference:
//   CBufferString::CBufferString(const char*)      -> init particle path buffer
//   CResourceSystem::Precache(obj, buf, context)   -> resource_system_precache
//   CParticleSystemMgr::CreateParticleEffect(...)  -> particle_create_effect
//   CParticleSystemMgr::SetControlPoint(...)       -> particle_set_control_point
//   CParticleSystemMgr::SetEntityBinding(...)      -> particle_set_entity_binding
//   globals: particle manager pointer, GameResourceServiceClientSystem object
// ===========================================================================
void* Resolve(const char* name) {
    (void)name;
    // return (void*)memory::ScanPattern(name);        // if Arctic keys patterns by name
    // return (void*)addresses::Get(name);              // if Arctic has a named-address table
    // return (void*)pattern::Find(name);               // whatever yours is called
    return nullptr;
}
uintptr_t ResolveGlobal(const char* name) {
    (void)name;
    // const auto snap = runtime_offsets::Current();
    // if (!snap) return 0;
    // const auto off = snap->Global(name);             // optional<size_t> in Lineups.cpp
    // return off ? *off : 0;
    return 0;
}

// Proven layout from the reference. Do not reorder or resize.
struct BufferString {
    uint32_t unk0;
    uint32_t unk1;
    union {
        uintptr_t ptr;
        uint8_t data[0xC8];
    } u;
    uintptr_t unk3;
    uintptr_t unk4;
};

struct DefaultPos {
    int64_t xy;
    int32_t z;
};

using InitPathFn = void*(__fastcall*)(void*, const char*);
using PrecacheFn = void(__fastcall*)(void*, void*, const char*);
using CreateEffectFn = uint32_t*(__fastcall*)(void*, uint32_t*, const char*, int, uint64_t, uint64_t, uint64_t, int);
using SetCpFn = bool(__fastcall*)(void*, uint32_t, int, const void*, int);
using BindFn = bool(__fastcall*)(void*, uint32_t, int, uintptr_t, int, void*, void*, int, uint64_t);

struct Engine {
    InitPathFn initPath = nullptr;
    PrecacheFn precache = nullptr;
    CreateEffectFn createEffect = nullptr;
    SetCpFn setCp = nullptr;
    BindFn bind = nullptr;
    uintptr_t managerOffset = 0;
    uintptr_t resourceOffset = 0;
    bool resolved = false;
    char missing[192] = {};
};

Engine g_engine;
std::vector<std::string> g_precached;

void AddMissing(char* dst, size_t cap, const char* name) {
    if (dst[0])
        strcat_s(dst, cap, ",");
    strcat_s(dst, cap, name);
}

void Init() {
    if (g_engine.resolved)
        return;
    g_engine.initPath = (InitPathFn)Resolve("CBufferString::CBufferString");
    g_engine.precache = (PrecacheFn)Resolve("CResourceSystem::Precache");
    g_engine.createEffect = (CreateEffectFn)Resolve("CParticleSystemMgr::CreateParticleEffect");
    g_engine.setCp = (SetCpFn)Resolve("CParticleSystemMgr::SetControlPoint");
    g_engine.bind = (BindFn)Resolve("CParticleSystemMgr::SetEntityBinding");
    g_engine.managerOffset = ResolveGlobal("dwParticleManager");
    g_engine.resourceOffset = ResolveGlobal("GameResourceServiceClientSystem");

    char miss[192] = {};
    if (!g_engine.initPath)
        AddMissing(miss, sizeof(miss), "CBufferString");
    if (!g_engine.precache)
        AddMissing(miss, sizeof(miss), "Precache");
    if (!g_engine.createEffect)
        AddMissing(miss, sizeof(miss), "CreateParticleEffect");
    if (!g_engine.setCp)
        AddMissing(miss, sizeof(miss), "SetControlPoint");
    if (!g_engine.bind)
        AddMissing(miss, sizeof(miss), "SetEntityBinding");
    if (!g_engine.managerOffset)
        AddMissing(miss, sizeof(miss), "particleManager");
    if (!g_engine.resourceOffset)
        AddMissing(miss, sizeof(miss), "resourceSystem");
    strncpy_s(g_engine.missing, miss, _TRUNCATE);
    g_engine.resolved = true;
}

bool EnsurePrecached(const char* path) {
    for (const auto& p : g_precached)
        if (p == path)
            return true;
    if (!g_engine.initPath || !g_engine.precache || !g_engine.resourceOffset)
        return false;

    const auto snap = runtime_offsets::Current();
    if (!snap)
        return false;

    BufferString buf{};
    buf.unk1 = 0xC00000C8u;
    g_engine.initPath(&buf, path);
    buf.unk4 = 'fcpv'; // writes "vpcf" little-endian - DO NOT "fix" this

    // Static object at client+offset, passed directly (not dereferenced).
    void* resource = (void*)(snap->client + g_engine.resourceOffset);
    g_engine.precache(resource, &buf, "");
    g_precached.push_back(path);
    return true;
}

void* Manager() {
    const auto snap = runtime_offsets::Current();
    if (!snap || !g_engine.managerOffset)
        return nullptr;
    void* mgr = nullptr;
    if (!local_memory::Read(snap->client + g_engine.managerOffset, &mgr, sizeof(mgr)))
        return nullptr;
    return mgr;
}

void SpawnDissolve(uintptr_t pawn) {
    Init();
    if (!settings.dissolve)
        return;
    if (!g_engine.createEffect || !g_engine.setCp || !g_engine.bind)
        return;
    if (!EnsurePrecached(settings.particlePath))
        return;
    void* mgr = Manager();
    if (!mgr)
        return;

    uint32_t handle = 0;
    g_engine.createEffect(mgr, &handle, settings.particlePath, 2, 0, 0, 0, 0);
    if (!handle)
        return;

    // Reference passes 0..255 floats, not 0..1.
    float col[3] = {settings.color[0] * 255.0f, settings.color[1] * 255.0f, settings.color[2] * 255.0f};
    g_engine.setCp(mgr, handle, settings.colorControlPoint, col, 0);

    DefaultPos dp{0x7f7fffff7f7fffffll, 0x7f7fffff}; // FLT_MAX sentinel = "use entity position"
    g_engine.bind(mgr, handle, 0, pawn, 1, nullptr, &dp, 1, 0);
    g_engine.bind(mgr, handle, 1, pawn, 1, nullptr, &dp, 1, 0);
}

// ---------------- layer 2: wisps ----------------

struct Wisp {
    aim_core::Vec3 pos, vel;
    float born = 0.f, life = 1.f, size = 2.f, phase = 0.f;
};

std::vector<Wisp> g_wisps;

float Now() {
    return (float)ImGui::GetTime();
}

void SpawnWisps(const aim_core::Vec3& origin, const aim_core::Vec3& velocity) {
    const int n = std::clamp(settings.wispCount, 0, 64);
    for (int i = 0; i < n; ++i) {
        const float a = (float)i * 2.39996323f; // golden angle
        const float rad = settings.wispSpread * std::sqrt((float)(i + 1) / (float)n);
        const float j1 = std::sin(a * 7.13f) * 0.5f + 0.5f;
        const float j2 = std::sin(a * 3.71f) * 0.5f + 0.5f;

        Wisp w{};
        w.pos = {origin.x + std::cos(a) * rad, origin.y + std::sin(a) * rad, origin.z + 6.0f + j1 * 26.0f};
        w.vel = {std::cos(a) * (2.0f + j1 * 4.0f) + velocity.x * 0.10f,
                 std::sin(a) * (2.0f + j2 * 4.0f) + velocity.y * 0.10f, settings.wispRise * (0.6f + j2 * 0.8f)};
        w.born = Now() + j1 * 0.18f;
        w.life = settings.wispLife * (0.7f + j2 * 0.6f);
        w.size = settings.wispSize * (0.6f + j1 * 0.9f);
        w.phase = j1 * 6.2831853f;
        g_wisps.push_back(w);
    }
    if (g_wisps.size() > 512)
        g_wisps.erase(g_wisps.begin(), g_wisps.begin() + (g_wisps.size() - 512));
}

// ---------------- kill tracking ----------------

struct Track {
    int health;
    float lastSeen;
    aim_core::Vec3 origin, vel;
};
std::map<uintptr_t, Track> g_tracked;

} // namespace

void Init() {
    ::arctic::souls::Init();
}

void Observe(uintptr_t pawn, int health, const aim_core::Vec3& origin, const aim_core::Vec3& velocity,
             bool killedByLocal) {
    if (!pawn)
        return;
    if (!settings.enabled)
        return;
    const float t = Now();

    const auto it = g_tracked.find(pawn);
    if (it == g_tracked.end()) {
        Track tr;
        tr.health = health;
        tr.lastSeen = t;
        tr.origin = origin;
        tr.vel = velocity;
        g_tracked[pawn] = tr;
        return;
    }
    Track& tr = it->second;
    const bool died = tr.health > 0 && health <= 0;
    tr.health = health;
    tr.lastSeen = t;
    tr.origin = origin;
    tr.vel = velocity;
    if (!died)
        return;
    if (settings.onlyMyKills && !killedByLocal) {
        g_tracked.erase(it);
        return;
    }

    if (settings.dissolve)
        SpawnDissolve(pawn);
    if (settings.wisps)
        SpawnWisps(origin, velocity);
    g_tracked.erase(it);
}

void Render(const WorldToScreen& w2s) {
    if (!settings.enabled || !settings.wisps || !w2s)
        return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    if (!dl)
        return;

    const float t = Now();
    const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.0f, 0.1f);

    for (std::size_t i = 0; i < g_wisps.size();) {
        Wisp& w = g_wisps[i];
        const float age = t - w.born;
        if (age > w.life) {
            g_wisps[i] = g_wisps.back();
            g_wisps.pop_back();
            continue;
        }
        if (age < 0.0f) {
            ++i;
            continue;
        }

        w.vel.z += 6.0f * dt;
        w.pos.x += w.vel.x * dt + std::cos(t * 2.1f + w.phase) * 4.0f * dt;
        w.pos.y += w.vel.y * dt + std::sin(t * 2.1f + w.phase) * 4.0f * dt;
        w.pos.z += w.vel.z * dt;

        float sx = 0.f, sy = 0.f;
        if (!w2s(w.pos, sx, sy)) {
            ++i;
            continue;
        }

        const float k = age / w.life;
        const float alpha = (1.0f - k) * (1.0f - k);
        const float size = w.size * (1.0f + k * 0.8f);

        const ImU32 glow =
            ImGui::GetColorU32(ImVec4(settings.color[0], settings.color[1], settings.color[2], 0.5f * alpha));
        const ImU32 core = ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.85f * alpha));
        dl->AddCircleFilled(ImVec2(sx, sy), size * 3.0f, glow, 12);
        dl->AddCircleFilled(ImVec2(sx, sy), size * 1.5f, glow, 12);
        dl->AddCircleFilled(ImVec2(sx, sy), size * 0.6f, core, 10);
        ++i;
    }

    for (auto it = g_tracked.begin(); it != g_tracked.end();) {
        if (t - it->second.lastSeen > 8.0f)
            it = g_tracked.erase(it);
        else
            ++it;
    }
}

void Reset() {
    g_wisps.clear();
    g_tracked.clear();
}

const char* Status() {
    ::arctic::souls::Init();
    if (g_engine.missing[0])
        return g_engine.missing;
    return "particle calls resolved";
}
} // namespace arctic::souls
