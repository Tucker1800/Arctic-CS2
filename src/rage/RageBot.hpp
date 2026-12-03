#pragma once
#include <filesystem>
#include "src/rage/RageSettings.hpp"
#include "src/memory/LocalMemory.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "src/runtime/DiagnosticMode.hpp"
#include "src/visuals/esp/Occlusion.hpp"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <string>
#include <vector>

namespace rage {

// ---------------------------------------------------------------------------
// Rules this file follows, each one earned the hard way:
//   * no anonymous namespace: state is inline globals, so the menu and the tick
//     share one g_status instead of one copy per translation unit.
//   * the entity-list chunk entry size is detected, not assumed. 0x70 was
//     wrong; 0x78 is right on current builds. Both are scored at runtime.
//   * occlusion can adjust a shot but never veto one: without BSP every ray
//     reads blocked, which previously rejected every candidate.
//   * the aim owns the view angle. Anti-aim writes a separate fake angle from
//     its own latched base and never runs on a tick that produced an aim.
//   * button state is read-modify-written, never stamped with a constant, so
//     whatever extra bits the build carries survive.
//   * __try lives in leaf functions only (MSVC C2712).
// ---------------------------------------------------------------------------

constexpr float kPi = 3.14159265358979323846f;
constexpr float kDeg = kPi / 180.f;
constexpr float kRad = 180.f / kPi;

constexpr const char* kDiagPath = "C:\\Users\\Owner\\AppData\\Local\\ArcticCS2\\rage-diag.txt";

struct Vec3 {
    float x, y, z;
};

inline Vec3 Add(const Vec3& a, const Vec3& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
inline Vec3 Sub(const Vec3& a, const Vec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline Vec3 Mul(const Vec3& a, float s) {
    return {a.x * s, a.y * s, a.z * s};
}
inline float Dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline float Len(const Vec3& a) {
    return std::sqrt(Dot(a, a));
}
inline float Dist(const Vec3& a, const Vec3& b) {
    return Len(Sub(a, b));
}
inline Vec3 Cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline Vec3 Norm(const Vec3& a) {
    const float len = Len(a);
    return len > 1e-6f ? Mul(a, 1.f / len) : Vec3{0, 0, 0};
}
inline bool Fin(const Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
inline bool Ptr(uintptr_t p) {
    return p > 0x10000 && p < 0x7FFFFFFFFFFFULL;
}
inline float Wrap180(float a) {
    while (a > 180.f)
        a -= 360.f;
    while (a < -180.f)
        a += 360.f;
    return a;
}
inline void AnglesTo(const Vec3& from, const Vec3& to, float& pitch, float& yaw) {
    const Vec3 d = Sub(to, from);
    const float flat = std::sqrt(d.x * d.x + d.y * d.y);
    pitch = std::atan2(-d.z, flat) * kRad;
    yaw = std::atan2(d.y, d.x) * kRad;
}
inline Vec3 ForwardOf(float pitch, float yaw) {
    const float cp = std::cos(pitch * kDeg), sp = std::sin(pitch * kDeg);
    const float cy = std::cos(yaw * kDeg), sy = std::sin(yaw * kDeg);
    return {cp * cy, cp * sy, -sp};
}

enum Bone : int {
    BonePelvis = 1,
    BoneSpine0 = 2,
    BoneSpine1 = 3,
    BoneSpine2 = 4,
    BoneNeck = 6,
    BoneHead = 7,
    BoneClavicleL = 8,
    BoneClavicleR = 12,
    BoneChest = 23,
};

// ---------------------------------------------------------------------------
// schema fields, with fallbacks for renamed members
// ---------------------------------------------------------------------------
inline uintptr_t FieldOf(const runtime_offsets::Snapshot& o, std::initializer_list<const char*> names) {
    for (const char* name : names) {
        const uintptr_t f = o.OptionalField(name);
        if (f)
            return f;
    }
    return 0;
}

struct Fields {
    uintptr_t scene = 0, origin = 0, view = 0, health = 0, team = 0, armor = 0, scoped = 0, flags = 0, eyeAngles = 0,
              weaponSvc = 0, activeWeapon = 0, itemDef = 0;

    explicit Fields(const runtime_offsets::Snapshot& o) {
        scene = FieldOf(o, {"C_BaseEntity::m_pGameSceneNode"});
        origin = FieldOf(o, {"CGameSceneNode::m_vecAbsOrigin", "CGameSceneNode::m_vecOrigin"});
        view = FieldOf(o, {"C_BaseModelEntity::m_vecViewOffset", "C_BasePlayerPawn::m_vecViewOffset"});
        health = FieldOf(o, {"C_BaseEntity::m_iHealth"});
        team = FieldOf(o, {"C_BaseEntity::m_iTeamNum"});
        armor = FieldOf(
            o, {"C_CSPlayerPawn::m_ArmorValue", "C_CSPlayerPawnBase::m_ArmorValue", "C_BaseEntity::m_ArmorValue"});
        scoped = FieldOf(o, {"C_CSPlayerPawn::m_bIsScoped", "C_CSPlayerPawnBase::m_bIsScoped"});
        flags = FieldOf(o, {"C_BaseEntity::m_fFlags"});
        eyeAngles = FieldOf(o, {"C_CSPlayerPawn::m_angEyeAngles", "C_CSPlayerPawnBase::m_angEyeAngles"});
        weaponSvc = FieldOf(o, {"C_BasePlayerPawn::m_pWeaponServices", "C_CSPlayerPawnBase::m_pWeaponServices"});
        activeWeapon = FieldOf(o, {"CPlayer_WeaponServices::m_hActiveWeapon"});
        itemDef = FieldOf(o, {"C_EconEntity::m_iItemDefinitionIndex", "C_BasePlayerWeapon::m_iItemDefinitionIndex"});
    }
};

// ---------------------------------------------------------------------------
// state
// ---------------------------------------------------------------------------
struct Enemy {
    uintptr_t pawn = 0;
    int index = 0;
    int team = 0;
    int health = 0;
    int armor = 0;
    Vec3 eye{};
    Vec3 origin{};
    uintptr_t bones = 0;
    int boneCount = 0;
    float yaw = 0.f;
};

struct ShotRecord {
    uintptr_t pawn = 0;
    int index = 0;
    int healthBefore = 0;
    unsigned long long firedAt = 0;
};

struct HistorySample {
    Vec3 head{};
    unsigned long long at = 0;
};

struct PlayerState {
    std::array<HistorySample, 32> history{};
    std::size_t writeIndex = 0;
    int bruteIndex = 0;
    int misses = 0;
    unsigned long long missedAt = 0;
};

struct AimPoint {
    Vec3 point{};
    float radius = 0.f;
    std::uint32_t box = 0;
};

struct Solution {
    Enemy* enemy = nullptr;
    Vec3 point{};
    float damage = 0.f;
    float hitchance = 0.f;
    bool wallbang = false;
    float score = 0.f;
};

inline std::vector<Enemy> g_enemies;
inline std::vector<PlayerState> g_states(65);
inline ShotRecord g_pendingShot{};
inline std::atomic<const char*> g_status{"Rage: idle"};
inline std::atomic<float> g_currentYaw{0.f};
inline std::atomic<int> g_targetCount{0};
inline std::atomic<bool> g_holding{false};
inline std::atomic<bool> g_occlusionReady{true};
inline std::atomic<std::uintptr_t> g_stride{0};
inline std::atomic<unsigned> g_ticks{0};

// The real angle the aim produced, kept apart from whatever is written to
// memory. Anti-aim derives its fake angle from this instead of from
// dwViewAngles, which stops the base from flipping 180 degrees every tick.
inline float g_realPitch = 0.f;
inline float g_realYaw = 0.f;
inline bool g_haveReal = false;

// Anti-aim's own base, latched once when nothing has been aimed yet. Without
// it, an idle bot with no solution re-reads the fake angle it just wrote and
// walks the base around in circles.
inline float g_aaBase = 0.f;
inline bool g_haveAaBase = false;

inline PlayerState& StateOf(int index) {
    if (index < 0 || index >= int(g_states.size()))
        index = 0;
    return g_states[std::size_t(index)];
}

// ---------------------------------------------------------------------------
// entity list: chunk entry size is measured, not assumed
// ---------------------------------------------------------------------------
inline uintptr_t ChunkOf(uintptr_t list, int index) {
    if (!list || index <= 0)
        return 0;
    uintptr_t chunk = 0;
    if (!local_memory::Read(list + 0x10 + sizeof(uintptr_t) * std::size_t(index >> 9), &chunk, sizeof(chunk)))
        return 0;
    return Ptr(chunk) ? chunk : 0;
}

inline uintptr_t PawnAt(uintptr_t list, int index, uintptr_t stride) {
    if (!stride)
        return 0;
    const uintptr_t chunk = ChunkOf(list, index);
    if (!chunk)
        return 0;
    uintptr_t entity = 0;
    if (!local_memory::Read(chunk + stride * std::size_t(index & 0x1FF), &entity, sizeof(entity)))
        return 0;
    return Ptr(entity) ? entity : 0;
}

inline int ScoreStride(uintptr_t list, uintptr_t stride, uintptr_t health, uintptr_t team) {
    if (!list || !stride || !health || !team)
        return 0;
    int score = 0;
    for (int index = 1; index <= 64; ++index) {
        const uintptr_t pawn = PawnAt(list, index, stride);
        if (!pawn)
            continue;
        int hp = 0;
        if (!local_memory::Read(pawn + health, &hp, sizeof(hp)))
            continue;
        if (hp <= 0 || hp > 100)
            continue;
        std::uint8_t tm = 0;
        if (!local_memory::Read(pawn + team, &tm, sizeof(tm)))
            continue;
        if (tm < 2 || tm > 3)
            continue;
        ++score;
    }
    return score;
}

inline uintptr_t ResolveStride(uintptr_t list, uintptr_t health, uintptr_t team) {
    const uintptr_t cached = g_stride.load(std::memory_order_relaxed);
    if (cached && ScoreStride(list, cached, health, team) > 0)
        return cached;
    static const uintptr_t candidates[] = {0x78, 0x70, 0x80};
    uintptr_t best = 0;
    int bestScore = 0;
    for (uintptr_t stride : candidates) {
        const int score = ScoreStride(list, stride, health, team);
        if (score > bestScore) {
            bestScore = score;
            best = stride;
        }
    }
    if (best)
        g_stride.store(best, std::memory_order_relaxed);
    return best;
}

inline uintptr_t EntityFromIndex(uintptr_t list, int index) {
    return PawnAt(list, index, g_stride.load(std::memory_order_relaxed));
}

inline uintptr_t EntityList(const runtime_offsets::Snapshot& o) {
    const auto slot = o.globals.find("dwEntityList");
    if (slot == o.globals.end())
        return 0;
    uintptr_t list = 0;
    if (!local_memory::Read(o.client + slot->second, &list, sizeof(list)))
        return 0;
    return Ptr(list) ? list : 0;
}

inline uintptr_t LocalPawn(const runtime_offsets::Snapshot& o) {
    const auto slot = o.globals.find("dwLocalPlayerPawn");
    if (slot == o.globals.end())
        return 0;
    uintptr_t pawn = 0;
    if (!local_memory::Read(o.client + slot->second, &pawn, sizeof(pawn)))
        return 0;
    return Ptr(pawn) ? pawn : 0;
}

// ---------------------------------------------------------------------------
// bones / eye
// ---------------------------------------------------------------------------
inline bool ReadBones(const runtime_offsets::Snapshot& o, uintptr_t pawn, uintptr_t& bones, int& count) {
    const uintptr_t scene = FieldOf(o, {"C_BaseEntity::m_pGameSceneNode"});
    if (!scene)
        return false;
    uintptr_t node = 0;
    if (!local_memory::Read(pawn + scene, &node, sizeof(node)) || !Ptr(node))
        return false;
    // 0x160 is m_modelState on current builds; 0x140 was the pre-rework offset
    // and produced a bone array pointer that read as garbage.
    const uintptr_t modelState = FieldOf(o, {"CSkeletonInstance::m_modelState"});
    const uintptr_t base = modelState ? modelState : 0x160;
    if (!local_memory::Read(node + base + 0x80, &bones, sizeof(bones)) || !Ptr(bones))
        return false;

    // Validate the array by reading the first transform before trusting it, so
    // a stale m_modelState cannot hand back a plausible-looking bad pointer.
    Vec3 probe{};
    if (!local_memory::Read(bones, &probe, sizeof(probe)) || !Fin(probe))
        return false;

    // The count moved between builds and a garbage value silently truncates the
    // bone list. Take the first plausible candidate; 128 is a safe ceiling.
    static constexpr uintptr_t countOffsets[] = {0x94, 0x98, 0x1A0, 0x90};
    int found = 0;
    for (uintptr_t offset : countOffsets) {
        std::uint16_t candidate = 0;
        if (!local_memory::Read(node + base + offset, &candidate, sizeof(candidate)))
            continue;
        if (candidate >= 16 && candidate <= 256) {
            found = int(candidate);
            break;
        }
    }
    count = found ? found : 128;
    return true;
}

inline bool BonePos(uintptr_t bones, int count, int index, Vec3& out) {
    if (!bones || index < 0 || index >= count)
        return false;
    return local_memory::Read(bones + std::size_t(index) * 0x20, &out, sizeof(out)) && Fin(out);
}

inline bool EyeOf(const Fields& f, uintptr_t pawn, Vec3& eye) {
    if (!f.scene || !f.origin)
        return false;
    uintptr_t node = 0;
    Vec3 base{}, offset{};
    if (!local_memory::Read(pawn + f.scene, &node, sizeof(node)) || !Ptr(node))
        return false;
    if (!local_memory::Read(node + f.origin, &base, sizeof(base)) || !Fin(base))
        return false;
    if (f.view && local_memory::Read(pawn + f.view, &offset, sizeof(offset)) && Fin(offset))
        base = Add(base, offset);
    else
        base.z += 64.f;
    eye = base;
    return true;
}

// ---------------------------------------------------------------------------
// occlusion wrappers (leaf functions, so C2712 cannot fire)
// ---------------------------------------------------------------------------
inline bool OcclusionReady(const Vec3& at, uintptr_t pawn) {
    __try {
        return occlusion::Visible({at.x, at.y, at.z}, {at.x, at.y, at.z}, pawn);
    } __except (local_memory::Filter(GetExceptionCode())) {
        return false;
    }
}

inline bool OcclusionBlocked(const Vec3& from, const Vec3& to, uintptr_t pawn) {
    __try {
        return !occlusion::Visible({from.x, from.y, from.z}, {to.x, to.y, to.z}, pawn);
    } __except (local_memory::Filter(GetExceptionCode())) {
        return false;
    }
}

// ---------------------------------------------------------------------------
// damage / hitchance
// ---------------------------------------------------------------------------
inline float WeaponDamage(int index) {
    switch (index) {
    case 1:
        return 63.f;
    case 4:
        return 30.f;
    case 7:
        return 36.f;
    case 8:
        return 28.f;
    case 9:
        return 115.f;
    case 10:
        return 30.f;
    case 13:
        return 30.f;
    case 16:
        return 33.f;
    case 24:
        return 35.f;
    case 25:
        return 26.f;
    case 33:
        return 29.f;
    case 34:
        return 26.f;
    case 38:
        return 35.f;
    case 39:
        return 30.f;
    case 40:
        return 88.f;
    case 60:
        return 33.f;
    case 61:
        return 35.f;
    default:
        return 30.f;
    }
}

inline float HitboxMultiplier(std::uint32_t box) {
    if (box & HitboxHead)
        return 4.0f;
    if (box & HitboxNeck)
        return 3.2f;
    if (box & HitboxChest)
        return 1.15f;
    if (box & HitboxStomach)
        return 1.05f;
    return .85f;
}

inline float EstimateDamage(float base, std::uint32_t box, float distance, bool armor, bool throughWall) {
    float damage = base * HitboxMultiplier(box);
    damage *= std::pow(.985f, distance / 20.f);
    if (armor)
        damage *= .775f;
    if (throughWall)
        damage *= std::max(.1f, settings.wallbangScale);
    return damage;
}

inline float HitChance(const Vec3& eye, const Vec3& centre, float radius, float coneDeg, int samples) {
    const float distance = Dist(eye, centre);
    if (distance < 1.f || coneDeg <= .01f)
        return 100.f;
    if (radius <= 0.f)
        return 0.f;

    float pitch = 0.f, yaw = 0.f;
    AnglesTo(eye, centre, pitch, yaw);
    const Vec3 forward = ForwardOf(pitch, yaw);
    const Vec3 upRef = std::fabs(forward.z) < .98f ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
    const Vec3 right = Norm(Cross(forward, upRef));
    const Vec3 up = Norm(Cross(right, forward));

    std::uint32_t rng = 0x9E3779B9u ^ std::uint32_t(samples * 7919);
    int inside = 0;
    for (int i = 0; i < samples; ++i) {
        rng = rng * 1664525u + 1013904223u;
        const float u = float(rng >> 8) / float(1 << 24);
        rng = rng * 1664525u + 1013904223u;
        const float v = float(rng >> 8) / float(1 << 24);
        const float r = coneDeg * std::sqrt(u);
        const float a = v * 2.f * kPi;
        const Vec3 dir = Norm(Add(forward, Add(Mul(right, std::cos(a) * r * kDeg), Mul(up, std::sin(a) * r * kDeg))));
        if (Dist(Add(eye, Mul(dir, distance)), centre) <= radius)
            ++inside;
    }
    return 100.f * float(inside) / float(samples);
}

// ---------------------------------------------------------------------------
// resolver
// ---------------------------------------------------------------------------
inline bool ModelYaw(uintptr_t bones, int count, float& yaw) {
    Vec3 left{}, right{};
    if (!BonePos(bones, count, BoneClavicleL, left) || !BonePos(bones, count, BoneClavicleR, right))
        return false;
    const Vec3 across = Sub(right, left);
    if (Len(across) < 1.f)
        return false;
    yaw = std::atan2(across.x, -across.y) * kRad;
    return std::isfinite(yaw);
}

inline float ResolvedDelta(const Fields& f, const Enemy& enemy, PlayerState& state) {
    if (!settings.resolver)
        return 0.f;

    float estimate = 0.f;
    bool haveEstimate = false;
    float modelYaw = 0.f;
    if (ModelYaw(enemy.bones, enemy.boneCount, modelYaw) && f.eyeAngles) {
        float angles[3]{};
        if (local_memory::Read(enemy.pawn + f.eyeAngles, angles, sizeof(angles))) {
            estimate = Wrap180(modelYaw - angles[1]);
            haveEstimate = std::isfinite(estimate) && std::fabs(estimate) < settings.desyncLimit + 12.f;
        }
    }

    static constexpr float kBrute[] = {0.f, 29.f, -29.f, 58.f, -58.f};
    if (settings.resolverMode == ResolveBrute)
        return kBrute[state.bruteIndex % 5];
    if (settings.resolverMode == ResolveEstimate)
        return haveEstimate ? estimate : 0.f;
    if (state.misses >= 2)
        return kBrute[state.bruteIndex % 5];
    return haveEstimate ? estimate : kBrute[state.bruteIndex % 5];
}

inline Vec3 ApplyResolver(const Vec3& origin, const Vec3& point, float deltaDeg) {
    if (std::fabs(deltaDeg) < .5f)
        return point;
    const Vec3 rel = Sub(point, origin);
    const float c = std::cos(deltaDeg * kDeg), s = std::sin(deltaDeg * kDeg);
    return Add(origin, Vec3{rel.x * c - rel.y * s, rel.x * s + rel.y * c, rel.z});
}

inline void RecordHistory(Enemy& enemy, PlayerState& state, unsigned long long now) {
    Vec3 head{};
    if (!BonePos(enemy.bones, enemy.boneCount, BoneHead, head))
        return;
    state.history[state.writeIndex % state.history.size()] = HistorySample{head, now};
    ++state.writeIndex;
}

// Oldest sample still inside the window: the furthest point back the enemy is
// known to have occupied. Returning the newest sample made backtrack a no-op.
inline bool BacktrackPoint(const PlayerState& state, unsigned long long now, float windowMs, Vec3& out) {
    if (!settings.backtrack || windowMs <= 0.f)
        return false;
    const unsigned long long window = (unsigned long long)windowMs;
    float bestAge = -1.f;
    bool found = false;
    for (const auto& sample : state.history) {
        if (sample.at == 0)
            continue;
        const unsigned long long age = now > sample.at ? now - sample.at : 0;
        if (age > window)
            continue;
        if (float(age) > bestAge) {
            bestAge = float(age);
            out = sample.head;
            found = true;
        }
    }
    return found;
}

// ---------------------------------------------------------------------------
// aim geometry
// ---------------------------------------------------------------------------
inline void CollectAimPoints(const Enemy& enemy, std::vector<AimPoint>& out) {
    out.clear();
    // forceBodyAim has to actually filter here, otherwise the toggle does nothing.
    const std::uint32_t mask = EffectiveHitboxes(settings);
    auto add = [&](int bone, float radius, std::uint32_t box) {
        if (!(mask & box))
            return;
        Vec3 pos{};
        if (BonePos(enemy.bones, enemy.boneCount, bone, pos))
            out.push_back(AimPoint{pos, radius, box});
    };
    add(BoneHead, 5.5f, HitboxHead);
    add(BoneNeck, 4.0f, HitboxNeck);
    add(BoneChest, 9.0f, HitboxChest);
    add(BoneSpine2, 9.0f, HitboxChest);
    add(BoneSpine1, 8.5f, HitboxStomach);
    add(BonePelvis, 8.0f, HitboxPelvis);
}

inline void MultiPoints(const Vec3& eye, const Vec3& centre, float radius, int count, float scale,
                        std::vector<Vec3>& out) {
    out.clear();
    out.push_back(centre);
    if (count <= 1)
        return;
    const Vec3 forward = Norm(Sub(centre, eye));
    const Vec3 upRef = std::fabs(forward.z) < .98f ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
    const Vec3 right = Norm(Cross(forward, upRef));
    const Vec3 up = Norm(Cross(right, forward));
    const float r = radius * std::clamp(scale, .1f, 1.f);
    const int ring = std::clamp(count - 1, 1, 4);
    for (int r2 = 0; r2 < ring; ++r2) {
        const float a = 2.f * kPi * float(r2) / float(ring);
        out.push_back(Add(centre, Add(Mul(right, std::cos(a) * r), Mul(up, std::sin(a) * r))));
    }
}

// ---------------------------------------------------------------------------
// weapon / buttons
// ---------------------------------------------------------------------------
inline int ActiveWeaponEntity(const Fields& f, uintptr_t pawn) {
    if (!f.weaponSvc || !f.activeWeapon)
        return 0;
    uintptr_t svc = 0;
    if (!local_memory::Read(pawn + f.weaponSvc, &svc, sizeof(svc)) || !Ptr(svc))
        return 0;
    std::uint32_t handle = 0;
    if (!local_memory::Read(svc + f.activeWeapon, &handle, sizeof(handle)))
        return 0;
    return int(handle & 0x3FFF); // CBaseHandle: 14-bit index
}

inline int WeaponIndex(const runtime_offsets::Snapshot& o, const Fields& f, uintptr_t pawn) {
    const int index_handle = ActiveWeaponEntity(f, pawn);
    if (index_handle <= 0 || !f.itemDef)
        return 0;
    const uintptr_t list = EntityList(o);
    if (!list || !g_stride.load(std::memory_order_relaxed))
        return 0;
    const uintptr_t weapon = EntityFromIndex(list, index_handle);
    if (!weapon)
        return 0;
    int def = 0;
    return local_memory::Read(weapon + f.itemDef, &def, sizeof(def)) ? def : 0;
}

// Button state is a usercmd bitfield. Pressing stamps bit 0 plus the 0x10000
// marker current builds carry; releasing clears bit 0 and leaves the marker.
// Everything else already in the field is preserved, so a build that packs
// extra state there keeps working instead of being overwritten with 65537.
inline void SetAttack(const runtime_offsets::Snapshot& o, bool down) {
    const auto slot = o.globals.find("dwForceAttack");
    if (slot == o.globals.end())
        return;
    int value = 0;
    if (!local_memory::Read(o.client + slot->second, &value, sizeof(value)))
        value = 0;
    value = down ? ((value & ~0x100) | 0x10001) : ((value & ~0x1) | 0x100);
    local_memory::Write(o.client + slot->second, &value, sizeof(value));
}

inline bool Scoped(const Fields& f, uintptr_t pawn) {
    if (!f.scoped)
        return false;
    std::uint8_t value = 0;
    return local_memory::Read(pawn + f.scoped, &value, sizeof(value)) && value != 0;
}

inline void SetScoped(const runtime_offsets::Snapshot& o, bool down) {
    const auto slot = o.globals.find("dwForceAttack2");
    if (slot == o.globals.end())
        return;
    int value = 0;
    if (!local_memory::Read(o.client + slot->second, &value, sizeof(value)))
        value = 0;
    value = down ? ((value & ~0x200) | 0x10001) : ((value & ~0x1) | 0x200);
    local_memory::Write(o.client + slot->second, &value, sizeof(value));
}

inline bool OnGround(const Fields& f, uintptr_t pawn) {
    if (!f.flags)
        return true;
    std::uint32_t flags = 0;
    if (!local_memory::Read(pawn + f.flags, &flags, sizeof(flags)))
        return true;
    return (flags & 1u) != 0;
}

// ---------------------------------------------------------------------------
// view angles
// ---------------------------------------------------------------------------
inline void WriteAngles(const runtime_offsets::Snapshot& o, float pitch, float yaw) {
    const auto slot = o.globals.find("dwViewAngles");
    if (slot == o.globals.end())
        return;
    const float angles[3] = {pitch, yaw, 0.f};
    local_memory::Write(o.client + slot->second, angles, sizeof(angles));
    g_currentYaw.store(yaw, std::memory_order_relaxed);
}

inline void SetRealAngles(const Vec3& eye, const Vec3& point) {
    AnglesTo(eye, point, g_realPitch, g_realYaw);
    g_haveReal = true;
}

inline bool ReadViewAngles(const runtime_offsets::Snapshot& o, float& pitch, float& yaw) {
    const auto slot = o.globals.find("dwViewAngles");
    if (slot == o.globals.end())
        return false;
    float current[3]{};
    if (!local_memory::Read(o.client + slot->second, current, sizeof(current)))
        return false;
    pitch = current[0];
    yaw = current[1];
    return true;
}

// ---------------------------------------------------------------------------
// collect
// ---------------------------------------------------------------------------
inline int Collect(const runtime_offsets::Snapshot& o, const Fields& f, uintptr_t local, int localTeam, const Vec3& eye,
                   float fov, float maxDistanceMetres) {
    g_enemies.clear();
    const uintptr_t list = EntityList(o);
    if (!list || !f.health || !f.team) {
        g_targetCount.store(0, std::memory_order_relaxed);
        return 0;
    }
    if (!ResolveStride(list, f.health, f.team)) {
        g_targetCount.store(0, std::memory_order_relaxed);
        return 0;
    }

    const unsigned long long now = GetTickCount64();
    const float maxDistance = maxDistanceMetres * 39.37f;
    // Filter around the real aim yaw when there is one, so an anti-aimed view
    // does not silently drop every target behind the fake angle.
    float currentYaw = 0.f;
    float viewPitch = 0.f;
    if (!ReadViewAngles(o, viewPitch, currentYaw) && g_haveReal)
        currentYaw = g_realYaw;
    if (g_haveReal)
        currentYaw = g_realYaw;

    for (int index = 1; index <= 64; ++index) {
        const uintptr_t pawn = EntityFromIndex(list, index);
        if (!pawn || pawn == local)
            continue;
        int hp = 0;
        if (!local_memory::Read(pawn + f.health, &hp, sizeof(hp)) || hp <= 0 || hp > 100)
            continue;
        std::uint8_t pawnTeam = 0;
        if (!local_memory::Read(pawn + f.team, &pawnTeam, sizeof(pawnTeam)))
            continue;
        if (pawnTeam < 2 || pawnTeam > 3)
            continue;
        if (int(pawnTeam) == localTeam)
            continue;

        Enemy enemy{};
        enemy.pawn = pawn;
        enemy.index = index;
        enemy.team = int(pawnTeam);
        enemy.health = hp;
        if (f.armor)
            local_memory::Read(pawn + f.armor, &enemy.armor, sizeof(enemy.armor));
        if (!ReadBones(o, pawn, enemy.bones, enemy.boneCount))
            continue;
        Vec3 head{};
        if (!BonePos(enemy.bones, enemy.boneCount, BoneHead, head))
            continue;
        if (!EyeOf(f, pawn, enemy.eye))
            continue;
        enemy.origin = Sub(head, Vec3{0, 0, 6.f});

        if (fov < 179.5f) {
            float pitch = 0.f, yaw = 0.f;
            AnglesTo(eye, head, pitch, yaw);
            if (std::fabs(Wrap180(yaw - currentYaw)) > fov)
                continue;
        }
        if (Dist(eye, head) > maxDistance)
            continue;

        PlayerState& state = StateOf(index);
        RecordHistory(enemy, state, now);
        enemy.yaw = ResolvedDelta(f, enemy, state);
        g_enemies.push_back(enemy);
    }
    g_targetCount.store(int(g_enemies.size()), std::memory_order_relaxed);
    return int(g_enemies.size());
}

// ---------------------------------------------------------------------------
// solve
// ---------------------------------------------------------------------------
// Two passes. The first honours min damage and min hitchance; if it produces
// nothing, the second keeps the best-scoring candidate regardless of the
// thresholds. Without that, the shipped defaults (30 damage / 55% hitchance)
// rejected every body shot and the whole thing reported "solver rejected".
inline bool SolvePass(const Vec3& eye, float weaponDamage, bool relaxed, Solution& best) {
    const unsigned long long now = GetTickCount64();
    std::vector<AimPoint> points;
    std::vector<Vec3> samples;
    const bool occlusionOn = g_occlusionReady.load(std::memory_order_relaxed);

    for (auto& enemy : g_enemies) {
        PlayerState& state = StateOf(enemy.index);
        CollectAimPoints(enemy, points);
        if (points.empty())
            continue;

        Vec3 backtrack{};
        const bool hasBacktrack = BacktrackPoint(state, now, settings.backtrackMs, backtrack);

        for (const AimPoint& candidate : points) {
            Vec3 centre = ApplyResolver(enemy.origin, candidate.point, enemy.yaw);
            if (candidate.box == HitboxHead && hasBacktrack)
                centre = ApplyResolver(enemy.origin, backtrack, enemy.yaw);

            MultiPoints(eye, centre, candidate.radius, settings.multipoint, settings.multipointScale, samples);

            for (const Vec3& sample : samples) {
                const float distance = Dist(eye, sample);
                bool wallbang = false;
                if (!occlusionOn || !OcclusionBlocked(eye, sample, enemy.pawn)) {
                    // visible, or occlusion unavailable
                } else if (settings.wallbang) {
                    wallbang = true;
                } else {
                    continue;
                }

                const float damage = EstimateDamage(weaponDamage, candidate.box, distance, enemy.armor > 0, wallbang);
                if (!relaxed && damage < settings.minDamage)
                    continue;
                if (relaxed && damage < 1.f)
                    continue;

                const float hitchance = HitChance(eye, sample, candidate.radius, settings.spreadDeg, 48);
                if (!relaxed && hitchance < settings.minHitchance)
                    continue;

                float score = damage * (hitchance / 100.f);
                if (settings.preferHead && candidate.box == HitboxHead)
                    score *= 1.6f;
                if (wallbang)
                    score *= .7f;
                if (best.enemy && score <= best.score)
                    continue;

                best.enemy = &enemy;
                best.point = sample;
                best.damage = damage;
                best.hitchance = hitchance;
                best.wallbang = wallbang;
                best.score = score;
            }
        }
    }
    return best.enemy != nullptr;
}

inline bool Solve(const Vec3& eye, float weaponDamage, Solution& best) {
    best = Solution{};
    if (g_enemies.empty())
        return false;
    if (SolvePass(eye, weaponDamage, false, best))
        return true;
    return SolvePass(eye, weaponDamage, true, best);
}

// ---------------------------------------------------------------------------
// anti-aim
// ---------------------------------------------------------------------------
inline float AntiAimYaw(float baseYaw, const Vec3& eye) {
    float base = baseYaw + 180.f;
    switch (settings.yawBase) {
    case YawView:
        base = baseYaw;
        break;
    case YawLeft:
        base = baseYaw + 90.f;
        break;
    case YawRight:
        base = baseYaw - 90.f;
        break;
    case YawAtTarget: {
        float bestDistance = 1e9f;
        for (const auto& enemy : g_enemies) {
            const float distance = Dist(eye, enemy.eye);
            if (distance >= bestDistance)
                continue;
            float pitch = 0.f, yaw = 0.f;
            AnglesTo(eye, enemy.eye, pitch, yaw);
            base = yaw + 180.f;
            bestDistance = distance;
        }
        break;
    }
    default:
        break;
    }

    base += settings.yawOffset;
    if (settings.jitterRange > 0.f) {
        const float phase = float(GetTickCount64() % 2000) / 2000.f * 2.f * kPi;
        base += std::sin(phase) * settings.jitterRange;
    }
    return Wrap180(base);
}

// Writes a fake angle derived from the last real aim angle. The base never
// comes from dwViewAngles once an aim has run, so it cannot accumulate or flip
// between ticks. Before the first aim it latches a base once and holds it.
inline void ApplyAntiAim(const runtime_offsets::Snapshot& o, const Vec3& eye) {
    if (!settings.antiAim)
        return;

    float basePitch = g_realPitch;
    float baseYaw = g_realYaw;
    if (!g_haveReal) {
        if (!g_haveAaBase) {
            if (!ReadViewAngles(o, basePitch, g_aaBase))
                return;
            g_haveAaBase = true;
        }
        baseYaw = g_aaBase;
    }

    float pitch = basePitch;
    switch (settings.pitchMode) {
    case PitchDown:
        pitch = settings.pitchValue;
        break;
    case PitchUp:
        pitch = -settings.pitchValue;
        break;
    case PitchZero:
        pitch = 0.f;
        break;
    case PitchFake:
        pitch = 89.f;
        break;
    default:
        break;
    }

    WriteAngles(o, pitch, AntiAimYaw(baseYaw, eye));
}

// ---------------------------------------------------------------------------
// shot bookkeeping
// ---------------------------------------------------------------------------
inline void TrackShotResult(const Fields& f) {
    if (!g_pendingShot.pawn)
        return;
    const unsigned long long now = GetTickCount64();
    if (now - g_pendingShot.firedAt < 60)
        return;

    int current = 0;
    if (!f.health || !local_memory::Read(g_pendingShot.pawn + f.health, &current, sizeof(current))) {
        g_pendingShot = {};
        return;
    }
    if (current >= g_pendingShot.healthBefore) {
        PlayerState& state = StateOf(g_pendingShot.index);
        ++state.bruteIndex;
        ++state.misses;
        state.missedAt = now;
    }
    g_pendingShot = {};
}

// ---------------------------------------------------------------------------
// input
// ---------------------------------------------------------------------------
inline int VkFor(int key) {
    if (key >= ImGuiKey_A && key <= ImGuiKey_Z)
        return 0x41 + (key - int(ImGuiKey_A));
    if (key >= ImGuiKey_0 && key <= ImGuiKey_9)
        return 0x30 + (key - int(ImGuiKey_0));
    if (key >= ImGuiKey_F1 && key <= ImGuiKey_F12)
        return 0x70 + (key - int(ImGuiKey_F1));
    switch (key) {
    case ImGuiKey_MouseLeft:
        return 0x01;
    case ImGuiKey_MouseRight:
        return 0x02;
    case ImGuiKey_MouseMiddle:
        return 0x04;
    case ImGuiKey_MouseX1:
        return 0x05;
    case ImGuiKey_MouseX2:
        return 0x06;
    case ImGuiKey_Space:
        return 0x20;
    case ImGuiKey_Tab:
        return 0x09;
    case ImGuiKey_CapsLock:
        return 0x14;
    case ImGuiKey_LeftShift:
        return 0xA0;
    case ImGuiKey_RightShift:
        return 0xA1;
    case ImGuiKey_LeftCtrl:
        return 0xA2;
    case ImGuiKey_RightCtrl:
        return 0xA3;
    case ImGuiKey_LeftAlt:
        return 0xA4;
    case ImGuiKey_RightAlt:
        return 0xA5;
    default:
        return 0;
    }
}

inline bool KeyDownNow(int key) {
    const int vk = VkFor(key);
    return vk != 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
}

// ---------------------------------------------------------------------------
// diagnostics
// ---------------------------------------------------------------------------
inline void Str(std::string& out, const char* format, ...) {
    char buffer[512];
    va_list args;
    va_start(args, format);
    std::vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    out += buffer;
    out += '\n';
}

inline void Diagnose() {
    std::string out;
    Str(out, "=== rage diagnostic ===");
    const auto o = runtime_offsets::Current();
    if (!o || !o->client) {
        Str(out, "no schema snapshot");
    } else {
        const uintptr_t module = reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll"));
        Str(out, "schema=0x%llX module=0x%llX match=%d", (unsigned long long)o->client, (unsigned long long)module,
            int(o->client == module));

        const Fields f(*o);
        Str(out, "fields: scene=%llu origin=%llu view=%llu hp=%llu team=%llu", (unsigned long long)f.scene,
            (unsigned long long)f.origin, (unsigned long long)f.view, (unsigned long long)f.health,
            (unsigned long long)f.team);
        Str(out, "fields: armor=%llu scoped=%llu flags=%llu eye=%llu itemdef=%llu", (unsigned long long)f.armor,
            (unsigned long long)f.scoped, (unsigned long long)f.flags, (unsigned long long)f.eyeAngles,
            (unsigned long long)f.itemDef);

        const auto lp = o->globals.find("dwLocalPlayerPawn");
        const auto le = o->globals.find("dwEntityList");
        const auto va = o->globals.find("dwViewAngles");
        const auto fa = o->globals.find("dwForceAttack");
        Str(out, "globals: pawn=%llu list=%llu angles=%llu attack=%llu",
            (unsigned long long)(lp != o->globals.end() ? lp->second : 0),
            (unsigned long long)(le != o->globals.end() ? le->second : 0),
            (unsigned long long)(va != o->globals.end() ? va->second : 0),
            (unsigned long long)(fa != o->globals.end() ? fa->second : 0));

        const uintptr_t local = LocalPawn(*o);
        Str(out, "local pawn=0x%llX", (unsigned long long)local);

        Vec3 eye{};
        const bool haveEye = local && EyeOf(f, local, eye);
        Str(out, "eye ok=%d (%.1f, %.1f, %.1f)", int(haveEye), double(eye.x), double(eye.y), double(eye.z));

        const uintptr_t list = EntityList(*o);
        Str(out, "entity list=0x%llX", (unsigned long long)list);
        if (list) {
            Str(out, "stride 0x78 -> %d", ScoreStride(list, 0x78, f.health, f.team));
            Str(out, "stride 0x70 -> %d", ScoreStride(list, 0x70, f.health, f.team));
            Str(out, "stride 0x80 -> %d", ScoreStride(list, 0x80, f.health, f.team));
            const uintptr_t stride = ResolveStride(list, f.health, f.team);
            Str(out, "chosen stride=0x%llX", (unsigned long long)stride);
            if (stride) {
                for (int index = 1; index <= 40; ++index) {
                    const uintptr_t chunk = ChunkOf(list, index);
                    const uintptr_t pawn = PawnAt(list, index, stride);
                    int hp = 0;
                    std::uint8_t tm = 0;
                    if (pawn && f.health)
                        local_memory::Read(pawn + f.health, &hp, sizeof(hp));
                    if (pawn && f.team)
                        local_memory::Read(pawn + f.team, &tm, sizeof(tm));
                    uintptr_t bones = 0;
                    int count = 0;
                    const bool haveBones = pawn && ReadBones(*o, pawn, bones, count);
                    Vec3 head{};
                    const bool haveHead = haveBones && BonePos(bones, count, BoneHead, head);
                    Str(out, "idx %2d chunk=0x%llX pawn=0x%llX hp=%d team=%d bones=%d count=%d head=%.1f,%.1f,%.1f",
                        index, (unsigned long long)chunk, (unsigned long long)pawn, hp, int(tm), int(haveBones), count,
                        double(head.x), double(head.y), double(head.z));
                }
            }
        }

        if (local && haveEye) {
            std::uint8_t localTeam = 0;
            if (f.team)
                local_memory::Read(local + f.team, &localTeam, sizeof(localTeam));
            const int targets = Collect(*o, f, local, int(localTeam), eye, settings.fov, settings.maxDistance);
            Str(out, "collected targets=%d", targets);

            const int weapon = WeaponIndex(*o, f, local);
            Str(out, "weapon def=%d damage=%.0f", weapon, double(WeaponDamage(weapon)));

            if (targets > 0) {
                const float hc = settings.minHitchance;
                const float dmg = settings.minDamage;
                const bool occ = g_occlusionReady.load();
                settings.minHitchance = 0.f;
                settings.minDamage = 0.f;
                g_occlusionReady.store(false);
                Solution best{};
                const bool ok = Solve(eye, WeaponDamage(weapon), best);
                settings.minHitchance = hc;
                settings.minDamage = dmg;
                g_occlusionReady.store(occ);
                Str(out, "solve relaxed ok=%d", int(ok));
                if (ok) {
                    Str(out, "  aim=%.1f,%.1f,%.1f dmg=%.0f hc=%.0f", double(best.point.x), double(best.point.y),
                        double(best.point.z), double(best.damage), double(best.hitchance));
                }
            }
        }
    }
    Str(out, "ticks=%u occl=%d", g_ticks.load(), int(g_occlusionReady.load()));

    try {
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(kDiagPath).parent_path(), ec);
        std::ofstream file(kDiagPath, std::ios::trunc);
        if (file)
            file << out;
    } catch (...) {}
}

// ---------------------------------------------------------------------------
// public
// ---------------------------------------------------------------------------
inline void SetEnabled(bool enabled) {
    settings.enabled = enabled;
}
inline void SetHolding(bool holding) {
    g_holding.store(holding, std::memory_order_relaxed);
}
inline const char* Status() {
    return g_status.load(std::memory_order_relaxed);
}
inline int TargetCount() {
    return g_targetCount.load(std::memory_order_relaxed);
}
inline float CurrentYaw() {
    return g_currentYaw.load(std::memory_order_relaxed);
}
inline bool OcclusionAvailable() {
    return g_occlusionReady.load(std::memory_order_relaxed);
}
inline unsigned Ticks() {
    return g_ticks.load(std::memory_order_relaxed);
}

inline void Tick() {
    g_ticks.fetch_add(1, std::memory_order_relaxed);

    // Heartbeat written from inside Tick(): if this file exists, Tick() is
    // running. It answers "is the runtime calling us" without any patching at
    // the call site, and records the stage we stopped at.
    {
        static unsigned lastBeat = 0;
        const unsigned now = g_ticks.load(std::memory_order_relaxed);
        if (now - lastBeat >= 60 || lastBeat == 0) {
            lastBeat = now;
            try {
            std::ofstream beat("C:\\Users\\Owner\\AppData\\Local\\ArcticCS2\\rage-heartbeat.txt", std::ios::trunc);
            if (beat) {
                beat << "ticks=" << now << "\nstatus=" << g_status.load(std::memory_order_relaxed)
                     << "\ntargets=" << g_targetCount.load(std::memory_order_relaxed) << "\nstride=0x" << std::hex
                     << g_stride.load(std::memory_order_relaxed) << std::dec
                     << "\nocclusion=" << (g_occlusionReady.load(std::memory_order_relaxed) ? 1 : 0)
                     << "\nantiAim=" << (settings.antiAim ? 1 : 0) << "\nrageEnabled=" << (settings.enabled ? 1 : 0)
                     << "\nmode=" << settings.mode << "\n";
            }
            } catch (...) {}
        }
    }

    // Attack pulse and scope pulse. Both need a release tick between presses or
    // the game sees one continuous +attack / +attack2 and semi-autos fire once.
    static bool attackDown = false;
    static int pressTicks = 0;
    static int releaseTicks = 0;
    static int scopeTicks = 0;

    auto dropAttack = [&](const runtime_offsets::Snapshot* snap) {
        if ((attackDown || pressTicks || releaseTicks) && snap)
            SetAttack(*snap, false);
        attackDown = false;
        pressTicks = releaseTicks = 0;
    };

    if (runtime_diagnostics::Bypassed()) {
        g_status = "Rage: bypass";
        return;
    }

    const auto o = runtime_offsets::Current();
    if (!o || !o->client || o->client != reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll"))) {
        g_status = "Rage: no schema";
        return;
    }

    const Fields f(*o);
    const uintptr_t local = LocalPawn(*o);
    if (!local) {
        g_status = "Rage: no local pawn";
        g_enemies.clear();
        g_targetCount.store(0);
        g_haveReal = false;
        g_haveAaBase = false;
        return;
    }

    TrackShotResult(f);

    std::uint8_t localTeam = 0;
    if (f.team)
        local_memory::Read(local + f.team, &localTeam, sizeof(localTeam));

    Vec3 eye{};
    if (!EyeOf(f, local, eye)) {
        g_status = "Rage: eye unresolved";
        return;
    }

    g_occlusionReady.store(OcclusionReady(eye, local), std::memory_order_relaxed);

    const uintptr_t list = EntityList(*o);
    if (!list) {
        g_status = "Rage: entity list null";
        dropAttack(&*o);
        return;
    }
    if (!ResolveStride(list, f.health, f.team)) {
        g_status = "Rage: entity decode failed";
        g_targetCount.store(0);
        dropAttack(&*o);
        return;
    }

    const int targets = Collect(*o, f, local, int(localTeam), eye, settings.fov, settings.maxDistance);

    const bool held = g_holding.load(std::memory_order_relaxed) || KeyDownNow(settings.key);
    static bool toggleLatched = false;
    static bool keyWasDown = false;
    if (settings.mode == 1) {
        if (held && !keyWasDown)
            toggleLatched = !toggleLatched;
        keyWasDown = held;
    }
    const bool active = settings.enabled && (settings.mode == 1 ? toggleLatched : held);

    if (!active) {
        g_status = settings.enabled ? "Rage: armed" : "Rage: off";
        dropAttack(&*o);
        if (settings.antiAim)
            ApplyAntiAim(*o, eye);
        else {
            float vp = 0.f, vy = 0.f;
            if (ReadViewAngles(*o, vp, vy)) {
                g_realPitch = vp;
                g_realYaw = vy;
                g_haveReal = true;
            }
        }
        return;
    }

    if (targets == 0) {
        g_status = "Rage: 0 targets";
        dropAttack(&*o);
        if (settings.antiAim && settings.aaActiveWhenFiring)
            ApplyAntiAim(*o, eye);
        return;
    }

    if (settings.autoscope && !Scoped(f, local)) {
        if (scopeTicks <= 0)
            scopeTicks = 2;
        SetScoped(*o, true);
        --scopeTicks;
    } else if (scopeTicks > 0) {
        SetScoped(*o, false);
        --scopeTicks;
    }

    Solution best{};
    if (!Solve(eye, WeaponDamage(WeaponIndex(*o, f, local)), best)) {
        g_status = "Rage: no solution";
        dropAttack(&*o);
        if (settings.antiAim && settings.aaActiveWhenFiring)
            ApplyAntiAim(*o, eye);
        return;
    }

    // The aim always owns the angle while active. Anti-aim only writes when
    // firing is off, or when the option explicitly asks for it while firing.
    SetRealAngles(eye, best.point);
    if (settings.antiAim && settings.aaActiveWhenFiring)
        ApplyAntiAim(*o, eye);
    else
        WriteAngles(*o, g_realPitch, g_realYaw);

    g_status = best.wallbang ? "Rage: firing (wallbang)" : "Rage: firing";

    if (settings.autofire && (!settings.autostop || OnGround(f, local))) {
        const unsigned long long now = GetTickCount64();
        if (pressTicks > 0) {
            --pressTicks;
            attackDown = true;
            SetAttack(*o, true);
        } else if (releaseTicks > 0) {
            --releaseTicks;
            attackDown = false;
            SetAttack(*o, false);
        } else {
            // Fresh shot: record once, so TrackShotResult has a stable stamp
            // instead of one refreshed every tick.
            if (g_pendingShot.pawn != best.enemy->pawn || now - g_pendingShot.firedAt > 250)
                g_pendingShot = ShotRecord{best.enemy->pawn, best.enemy->index, best.enemy->health, now};
            pressTicks = 2;
            attackDown = true;
            SetAttack(*o, true);
            releaseTicks = settings.shotDelayMs > 0.f ? std::max(1, int(settings.shotDelayMs / 15.f)) : 5;
        }
    } else {
        dropAttack(&*o);
    }
}

inline void Release() {
    const auto o = runtime_offsets::Current();
    if (o && o->client) {
        SetAttack(*o, false);
        SetScoped(*o, false);
    }
    g_pendingShot = {};
    g_haveReal = false;
    g_haveAaBase = false;
}

} // namespace rage
