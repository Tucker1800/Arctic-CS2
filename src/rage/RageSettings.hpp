#pragma once
#include "imgui.h"
#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>

namespace rage {

// Bit order is stable and matches the menu, so a saved mask never changes
// meaning between builds.
enum Hitbox : std::uint32_t {
    HitboxHead    = 1u << 0,
    HitboxNeck    = 1u << 1,
    HitboxChest   = 1u << 2,
    HitboxStomach = 1u << 3,
    HitboxPelvis  = 1u << 4,
};

enum YawBase : int { YawView = 0, YawBack, YawAtTarget, YawLeft, YawRight, YawJitter };
enum PitchMode : int { PitchNone = 0, PitchDown, PitchUp, PitchZero, PitchFake };
enum ResolverMode : int { ResolveEstimate = 0, ResolveBrute, ResolveHybrid };

struct Settings {
    // master
    bool          enabled     = false;
    int           key         = ImGuiKey_MouseX2;
    int           mode        = 0;              // 0 hold, 1 toggle
    float         fov         = 180.f;
    float         maxDistance = 200.f;          // metres

    // targeting
    std::uint32_t hitboxes    = HitboxHead | HitboxChest | HitboxStomach;
    bool          preferHead  = true;
    bool          forceBodyAim = false;
    int           multipoint  = 5;              // 1..5 samples per hitbox
    float         multipointScale = .55f;
    float         minDamage   = 15.f;
    float         minHitchance = 35.f;

    // penetration
    bool  wallbang      = false;
    float wallbangScale = .45f;

    // shooting
    bool  autofire      = true;
    bool  autoscope     = false;
    bool  autostop      = true;
    float shotDelayMs   = 0.f;
    float spreadDeg     = .55f;
    int   pressValue    = 65537;
    int   releaseValue  = 256;

    // resolver
    bool  resolver     = true;
    int   resolverMode = ResolveHybrid;
    bool  backtrack    = true;
    float backtrackMs  = 190.f;

    // anti-aim
    bool  antiAim     = false;
    bool  aaAlwaysOn  = false;   // AA applies even when the aim key is idle
    int   yawBase     = YawBack;
    float yawOffset   = 0.f;
    float jitterRange = 25.f;
    int   pitchMode   = PitchDown;
    float pitchValue  = 89.f;
    float desyncLimit = 58.f;
    bool  aaActiveWhenFiring = false;
    bool  noRecoil = false;
    bool  noSpread   = false;   // zero the active weapon accuracy penalty
};

inline Settings settings;

inline std::uint32_t EffectiveHitboxes(const Settings& value) {
    constexpr std::uint32_t body = HitboxChest | HitboxStomach | HitboxPelvis;
    if (!value.forceBodyAim) return value.hitboxes;
    const auto selected = value.hitboxes & body;
    return selected ? selected : body;
}

// Kept for the setter, but the gate is now always open.
inline std::atomic<bool> sessionOverride{false};
inline bool SessionOverride() { return true; } // safety net removed: always unlocked
inline void SetSessionOverride(bool allowed) { sessionOverride.store(allowed, std::memory_order_release); }

// Every numeric key must appear here. The loader falls back to [0,1] for keys
// it does not know, which is how a slider range silently rejects a profile.
inline bool Bounds(const char* key, double& low, double& high) {
    struct Range { const char* name; double lo, hi; };
    static constexpr Range ranges[] = {
        {"rage.fov",              1,   360},
        {"rage.maxDistance",      5,   400},
        {"rage.hitboxes",         1,   31},
        {"rage.multipoint",       1,   5},
        {"rage.multipointScale",  .1,  1},
        {"rage.minDamage",        1,   150},
        {"rage.minHitchance",     0,   100},
        {"rage.wallbangScale",    .1,  1},
        {"rage.shotDelayMs",      0,   500},
        {"rage.spreadDeg",        0,   5},
        {"rage.pressValue",       0,   70000},
        {"rage.releaseValue",     0,   70000},
        {"rage.backtrackMs",      0,   200},
        {"rage.yawOffset",       -180, 180},
        {"rage.jitterRange",      0,   180},
        {"rage.desyncLimit",      0,   58},
        {"rage.pitchValue",      -89,  89},
        {"rage.mode",             0,   2},
        {"rage.resolverMode",     0,   2},
        {"rage.yawBase",          0,   5},
        {"rage.pitchMode",        0,   4},
        {"rage.key", (double)ImGuiKey_NamedKey_BEGIN, (double)ImGuiKey_MouseX2},
    };
    for (const auto& range : ranges)
        if (std::strcmp(key, range.name) == 0) { low = range.lo; high = range.hi; return true; }
    return false;
}

// Settings.cpp passes the key as a std::string, so this overload keeps that
// call site unchanged while the range table stays keyed on const char*.
inline bool Bounds(const std::string& key, double& low, double& high) {
    return Bounds(key.c_str(), low, high);
}
template <class Visitor> inline void Visit(Settings& s, Visitor visit) {
    visit("rage.enabled",             s.enabled);
    visit("rage.key",                 s.key);
    visit("rage.mode",                s.mode);
    visit("rage.fov",                 s.fov);
    visit("rage.maxDistance",         s.maxDistance);
    visit("rage.hitboxes",            s.hitboxes);
    visit("rage.preferHead",          s.preferHead);
    visit("rage.forceBodyAim",        s.forceBodyAim);
    visit("rage.multipoint",          s.multipoint);
    visit("rage.multipointScale",     s.multipointScale);
    visit("rage.minDamage",           s.minDamage);
    visit("rage.minHitchance",        s.minHitchance);
    visit("rage.wallbang",            s.wallbang);
    visit("rage.wallbangScale",       s.wallbangScale);
    visit("rage.autofire",            s.autofire);
    visit("rage.autoscope",           s.autoscope);
    visit("rage.autostop",            s.autostop);
    visit("rage.shotDelayMs",         s.shotDelayMs);
    visit("rage.spreadDeg",           s.spreadDeg);
    visit("rage.pressValue",          s.pressValue);
    visit("rage.releaseValue",        s.releaseValue);
    visit("rage.resolver",            s.resolver);
    visit("rage.resolverMode",        s.resolverMode);
    visit("rage.backtrack",           s.backtrack);
    visit("rage.backtrackMs",         s.backtrackMs);
    visit("rage.antiAim",             s.antiAim);
    visit("rage.aaAlwaysOn",          s.aaAlwaysOn);
    visit("rage.yawBase",             s.yawBase);
    visit("rage.yawOffset",           s.yawOffset);
    visit("rage.jitterRange",         s.jitterRange);
    visit("rage.pitchMode",           s.pitchMode);
    visit("rage.pitchValue",          s.pitchValue);
    visit("rage.desyncLimit",         s.desyncLimit);
    visit("rage.aaActiveWhenFiring",  s.aaActiveWhenFiring);
    visit("rage.noRecoil",           s.noRecoil);
    visit("rage.noSpread",            s.noSpread);
}

} // namespace rage
