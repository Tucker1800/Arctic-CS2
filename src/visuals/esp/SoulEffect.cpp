#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "SoulEffect.hpp"
#include "src/memory/LocalMemory.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace arctic::souls {

Settings settings;

namespace {

constexpr const char* kPresetPath[] = {"particles/ambient_fx/ghost_player_whisps_ragdoll.vpcf",
                                       "particles/ambient_fx/ghost_player_whisps.vpcf", "particles/embedded/fade.vpcf"};
constexpr const char* kPresetName[] = {"Ghost wisps (ragdoll)", "Ghost wisps", "Fade dissolve"};
constexpr int kPresetCount = 3;

ParticleApi g_api{};
std::vector<std::string> g_precached;

struct alignas(8) BufferString {
    uint32_t unk0;
    uint32_t unk1;
    union {
        uintptr_t ptr;
        uint8_t data[0xC8];
    } u;
    uintptr_t unk3;
    uintptr_t unk4;
};
static_assert(sizeof(BufferString) >= 0xE0, "CBufferString layout changed");

struct DefaultPos {
    int64_t xy;
    int32_t z;
};

// Snapshot::Global() is std::map::at() and throws on a missing key.
uintptr_t GlobalOffset(const runtime_offsets::Snapshot& snap, const char* name) {
    const auto it = snap.globals.find(name);
    return it == snap.globals.end() ? 0 : it->second;
}

uintptr_t GlobalPtr(const char* name) {
    const auto snap = runtime_offsets::Current();
    if (!snap || !snap->client)
        return 0;
    const uintptr_t off = GlobalOffset(*snap, name);
    if (!off)
        return 0;
    void* value = nullptr;
    if (snap->particles && local_memory::Read(snap->particles + off, &value, sizeof(value)) && value)
        return reinterpret_cast<uintptr_t>(value);
    if (!local_memory::Read(snap->client + off, &value, sizeof(value)) || !value)
        return 0;
    return reinterpret_cast<uintptr_t>(value);
}

uintptr_t GlobalAddr(const char* name) {
    const auto snap = runtime_offsets::Current();
    if (!snap || !snap->client)
        return 0;
    const uintptr_t off = GlobalOffset(*snap, name);
    return off ? snap->client + off : 0;
}

uintptr_t ParticleManager() {
    uintptr_t mgr = ParticleManagerCall();
    if (!mgr) {
        const auto snap = runtime_offsets::Current();
        uintptr_t slot = 0;
        if (snap && snap->particles && local_memory::Read(snap->particles + 0x5FD8C0, &slot, sizeof slot))
            mgr = slot;
    }
    return mgr;
}

uintptr_t ResourceSystem() {
    uintptr_t res = GlobalAddr("GameResourceServiceClientSystem");
    if (!res)
        res = GlobalAddr("dwGameResourceServiceClientSystem");
    return res;
}

bool EffectApiReady() {
    return g_api.createEffect && g_api.setControlPoint && g_api.setEntityBinding;
}

bool PrecacheOnce(uintptr_t resource) {
    if (!g_api.initPath || !g_api.precache || !resource)
        return true;
    const std::string path = settings.particlePath;
    for (const auto& p : g_precached)
        if (p == path)
            return true;

    BufferString buffer{};
    buffer.unk1 = 0xC00000C8u;
    g_api.initPath(&buffer, settings.particlePath);
    buffer.unk4 = 'fcpv'; // little-endian "vpcf"; do not "fix"
    g_api.precache(reinterpret_cast<void*>(resource), &buffer, "");
    g_precached.push_back(path);
    return true;
}

void SpawnDissolve(uintptr_t pawn) {
    { static bool prd=false; if(!prd){ prd=true; ProbeRes(ResourceSystem()); } }
    { static bool vsd=false; if(!vsd){ vsd=true; ProbeVtScan(ParticleManager()); } }
    if (!EffectApiReady()) InstallParticleApi();
    if (!EffectApiReady()) InstallParticleApi();
    { FILE* f=fopen("C:/Users/Owner/Documents/Cheating/soul.log","a"); if(f){ std::fputs("spawn call\n",f); std::fclose(f);} }
    if (!settings.dissolve || !pawn || !EffectApiReady())
        return;
    const uintptr_t mgr = ParticleManager();
    { FILE* f=fopen("C:/Users/Owner/Documents/Cheating/soul.log","a"); if(f){ std::fprintf(f,"gate diss=%d pawn=%d ready=%d mgr=0x%llx\n",settings.dissolve?1:0,pawn?1:0,EffectApiReady()?1:0,(unsigned long long)mgr); std::fclose(f);} }
    if (!mgr)
        return;
    PrecacheOnce(ResourceSystem());

    unsigned handle = 0;
    { static bool probed = false; if (!probed) { probed = true; ProbeCreate(mgr, settings.particlePath); } }
    g_api.createEffect(reinterpret_cast<void*>(mgr), &handle, settings.particlePath, 2, 0, 0, 0, 0);
    { FILE* f=fopen("C:/Users/Owner/Documents/Cheating/soul.log","a"); if(f){ std::fprintf(f,"create mgr=0x%llx h=%u\n",(unsigned long long)mgr,handle); std::fclose(f);} }
    if (!handle)
        return;

    float colour[3] = {settings.color[0] * 255.0f, settings.color[1] * 255.0f, settings.color[2] * 255.0f};
    g_api.setControlPoint(reinterpret_cast<void*>(mgr), handle, settings.colorControlPoint, colour, 0);

    DefaultPos at{0x7f7fffff7f7fffffll, 0x7f7fffff};
    g_api.setEntityBinding(reinterpret_cast<void*>(mgr), handle, 0, pawn, 1, nullptr, &at, 1, 0);
    g_api.setEntityBinding(reinterpret_cast<void*>(mgr), handle, 1, pawn, 1, nullptr, &at, 1, 0);
    { FILE* f=fopen("C:/Users/Owner/Documents/Cheating/soul.log","a"); if(f){ std::fprintf(f,"bound h=%u\n",handle); std::fclose(f);} }
}

struct Wisp {
    aim_core::Vec3 pos, vel;
    float born, life, size, phase;
};

struct Soul {
    aim_core::Vec3 feet{}, core{}, drift{};
    float born = 0.0f, life = 2.6f, phase = 0.0f, size = 1.0f;
};

std::vector<Wisp> g_wisps;
std::vector<Soul> g_souls;

float Now() {
    return static_cast<float>(ImGui::GetTime());
}
float EaseOut(float t) {
    return 1.0f - (1.0f - t) * (1.0f - t);
}

void SpawnSoulBurst(const aim_core::Vec3& origin, const aim_core::Vec3& velocity) {
    const float t0 = Now();

    Soul soul{};
    soul.feet = origin;
    soul.core = {origin.x, origin.y, origin.z + 44.0f};
    soul.drift = {velocity.x * 0.06f, velocity.y * 0.06f, 26.0f};
    soul.born = t0;
    soul.life = std::max(0.8f, settings.wispLife * 1.35f);
    soul.phase = std::sin(origin.x * 0.11f + origin.y * 0.07f) * 3.14159f;
    soul.size = std::clamp(settings.wispSize * 1.5f, 1.5f, 9.0f);
    g_souls.push_back(soul);

    const int n = std::clamp(settings.wispCount, 0, 64);
    for (int i = 0; i < n; ++i) {
        const float a = static_cast<float>(i) * 2.39996323f;
        const float rad = settings.wispSpread * std::sqrt((static_cast<float>(i) + 1.0f) / static_cast<float>(n));
        const float j1 = std::sin(a * 7.13f) * 0.5f + 0.5f;
        const float j2 = std::sin(a * 3.71f) * 0.5f + 0.5f;
        Wisp w{};
        w.pos = {origin.x + std::cos(a) * rad, origin.y + std::sin(a) * rad, origin.z + 6.0f + j1 * 26.0f};
        w.vel = {std::cos(a) * (2.0f + j1 * 4.0f) + velocity.x * 0.10f,
                 std::sin(a) * (2.0f + j2 * 4.0f) + velocity.y * 0.10f, settings.wispRise * (0.6f + j2 * 0.8f)};
        w.born = t0 + j1 * 0.18f;
        w.life = settings.wispLife * (0.7f + j2 * 0.6f);
        w.size = settings.wispSize * (0.6f + j1 * 0.9f);
        w.phase = j1 * 6.2831853f;
        g_wisps.push_back(w);
    }
    if (g_wisps.size() > 640)
        g_wisps.erase(g_wisps.begin(), g_wisps.begin() + (g_wisps.size() - 640));
    if (g_souls.size() > 24)
        g_souls.erase(g_souls.begin(), g_souls.begin() + (g_souls.size() - 24));
}

struct Track {
    int health;
    float seen;
    aim_core::Vec3 origin, vel;
};
std::map<uintptr_t, Track> g_tracked;

void DrawGroundPulse(ImDrawList* dl, const Soul& s, float t, const WorldToScreen& w2s, ImU32 colour) {
    constexpr int kSegments = 28;
    const float radius = 10.0f + 62.0f * EaseOut(t);
    const float fade = (1.0f - t) * (1.0f - t) * 0.55f;
    if (fade <= 0.01f)
        return;

    const ImU32 edge = (colour & ~IM_COL32_A_MASK) | (static_cast<ImU32>(255.0f * fade) << IM_COL32_A_SHIFT);

    ImVec2 prev{};
    bool havePrev = false;
    for (int i = 0; i <= kSegments; ++i) {
        const float angle = 6.2831853f * static_cast<float>(i) / static_cast<float>(kSegments);
        float sx = 0.0f, sy = 0.0f;
        const aim_core::Vec3 p{s.feet.x + std::cos(angle) * radius, s.feet.y + std::sin(angle) * radius,
                               s.feet.z + 2.0f};
        const bool ok = w2s(p, sx, sy);
        if (ok && havePrev)
            dl->AddLine(prev, ImVec2(sx, sy), edge, 1.6f);
        prev = ImVec2(sx, sy);
        havePrev = ok;
    }
}

void DrawSoulOrb(ImDrawList* dl, const Soul& s, float t, const WorldToScreen& w2s) {
    const float rise = EaseOut(t);
    const float sway = std::sin(t * 5.5f + s.phase) * 6.0f * rise;
    const aim_core::Vec3 at{s.core.x + s.drift.x * rise + sway, s.core.y + s.drift.y * rise + sway * 0.6f,
                            s.core.z + s.drift.z * rise * 2.2f};

    float sx = 0.0f, sy = 0.0f;
    if (!w2s(at, sx, sy))
        return;

    const float alpha = (1.0f - t) * (1.0f - t);
    if (alpha <= 0.01f)
        return;

    const float pulse = 1.0f + 0.12f * std::sin(t * 9.0f + s.phase);
    const float r = s.size * (1.0f + 0.55f * t) * pulse;

    const ImVec4 base(settings.color[0], settings.color[1], settings.color[2], 1.0f);
    auto layer = [&](float radius, float a) {
        if (radius < 0.5f)
            return;
        dl->AddCircleFilled(ImVec2(sx, sy), radius, ImGui::GetColorU32(ImVec4(base.x, base.y, base.z, a * alpha)), 20);
    };
    layer(r * 3.4f, 0.16f);
    layer(r * 1.9f, 0.34f);
    layer(r * 0.95f, 0.80f);
    dl->AddCircleFilled(ImVec2(sx, sy), std::max(1.0f, r * 0.34f),
                        ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.88f * alpha)), 12);

    const float trail = 26.0f * s.size * 0.5f;
    float px = sx, py = sy;
    for (int i = 1; i <= 5; ++i) {
        const float k = static_cast<float>(i) / 5.0f;
        const float nx = sx + sway * 0.15f * k;
        const float ny = sy + trail * k;
        const float a = 0.42f * alpha * (1.0f - k);
        if (a > 0.01f)
            dl->AddLine(ImVec2(px, py), ImVec2(nx, ny), ImGui::GetColorU32(ImVec4(base.x, base.y, base.z, a)),
                        2.2f * (1.0f - k));
        px = nx;
        py = ny;
    }
}

} // namespace

void SetParticleApi(const ParticleApi& api) {
    g_api = api;
}

int PresetCount() {
    return kPresetCount;
}
const char* PresetName(int index) {
    return (index >= 0 && index < kPresetCount) ? kPresetName[index] : "";
}

void SetParticlePreset(int index) {
    if (index < 0 || index >= kPresetCount)
        index = 0;
    settings.particlePreset = index;
    std::snprintf(settings.particlePath, sizeof(settings.particlePath), "%s", kPresetPath[index]);
    g_precached.clear();
}

void Init() {}

void Observe(uintptr_t pawn, int health, const aim_core::Vec3& origin, const aim_core::Vec3& velocity,
             bool killedByLocal) {
    if (!settings.enabled || !pawn)
        return;
    const float t = Now();

    auto it = g_tracked.find(pawn);
    if (it == g_tracked.end()) {
        g_tracked[pawn] = Track{health, t, origin, velocity};
        return;
    }
    Track& tr = it->second;
    const bool died = tr.health > 0 && health <= 0;
    tr.health = health;
    tr.seen = t;
    tr.origin = origin;
    tr.vel = velocity;
    if (!died)
        return;

    if (!killedByLocal) {
        g_tracked.erase(it);
        return;
    }
    if (settings.dissolve)
        SpawnDissolve(pawn);
    if (settings.wisps)
        SpawnSoulBurst(origin, velocity);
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
    const ImU32 colour = ImGui::GetColorU32(ImVec4(settings.color[0], settings.color[1], settings.color[2], 1.0f));

    for (std::size_t i = 0; i < g_souls.size();) {
        Soul& s = g_souls[i];
        const float age = t - s.born;
        if (age > s.life) {
            g_souls[i] = g_souls.back();
            g_souls.pop_back();
            continue;
        }
        if (age < 0.0f) {
            ++i;
            continue;
        }
        const float k = age / s.life;
        DrawGroundPulse(dl, s, k, w2s, colour);
        DrawSoulOrb(dl, s, k, w2s);
        ++i;
    }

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

        float sx = 0.0f, sy = 0.0f;
        if (!w2s(w.pos, sx, sy)) {
            ++i;
            continue;
        }

        const float k = age / w.life;
        const float alpha = (1.0f - k) * (1.0f - k);
        const float twinkle = 0.75f + 0.25f * std::sin(t * 7.0f + w.phase);
        const float size = w.size * (1.0f + k * 0.8f) * twinkle;

        const ImU32 glow =
            ImGui::GetColorU32(ImVec4(settings.color[0], settings.color[1], settings.color[2], 0.45f * alpha));
        const ImU32 core = ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.85f * alpha));
        dl->AddCircleFilled(ImVec2(sx, sy), size * 3.0f, glow, 12);
        dl->AddCircleFilled(ImVec2(sx, sy), size * 1.5f, glow, 12);
        dl->AddCircleFilled(ImVec2(sx, sy), std::max(0.6f, size * 0.6f), core, 10);
        ++i;
    }

    for (auto it = g_tracked.begin(); it != g_tracked.end();) {
        if (t - it->second.seen > 8.0f)
            it = g_tracked.erase(it);
        else
            ++it;
    }
}

void Reset() {
    g_wisps.clear();
    g_souls.clear();
    g_tracked.clear();
    g_precached.clear();
}

const char* Status() {
    if (!settings.enabled)
        return "soul effect: off";
    if (!settings.wisps && !settings.dissolve)
        return "soul effect: nothing selected";

    const bool drawn = settings.wisps;
    if (!settings.dissolve)
        return drawn ? "ready: soul burst (engine dissolve off)" : "ready: dissolve only";

    if (!ParticleManager())
        return drawn ? "soul burst ready | dissolve: dwParticleSystemMgr missing"
                     : "dissolve: dwParticleSystemMgr missing";
    if (!EffectApiReady())
        return drawn ? "soul burst ready | dissolve: vtable slots unresolved" : "dissolve: vtable slots unresolved";
    return drawn ? "ready: soul burst + engine dissolve" : "ready: engine dissolve";
}

} // namespace arctic::souls
