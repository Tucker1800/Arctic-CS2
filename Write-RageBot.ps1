#Requires -Version 5.1
<#
.SYNOPSIS
    Writes a known-good src/rage/RageBot.hpp, replacing the damaged one.

.DESCRIPTION
    The previous file was truncated to ~134 lines by a failed patch run.
    This writes the canonical implementation in one operation:

      * no anonymous namespace, globals are inline (one instance across TUs)
      * <windows.h> for GetAsyncKeyState / GetTickCount64
      * occlusion adjusts a shot, never vetoes it
      * toggle mode latches on the press edge
      * the bind key is polled internally
      * __try/__except isolated so MSVC does not raise C2712
      * anti-aim applied after the shot press, so it is not overwritten

    The old file is copied to RageBot.hpp.damaged first.

.EXAMPLE
    .\Write-RageBot.ps1
    .\Write-RageBot.ps1 -NoBackup
#>
[CmdletBinding()]
param([string]$Root = '', [switch]$NoBackup)

$ErrorActionPreference = 'Stop'
if ([string]::IsNullOrWhiteSpace($Root)) {
    if (-not [string]::IsNullOrWhiteSpace($PSScriptRoot)) { $Root = $PSScriptRoot }
    elseif (-not [string]::IsNullOrWhiteSpace($MyInvocation.MyCommand.Path)) {
        $Root = Split-Path -Path $MyInvocation.MyCommand.Path -Parent
    } else { $Root = (Get-Location).Path }
}
$Root = (Resolve-Path -Path $Root).Path.TrimEnd('\', '/')

$rel  = 'src/rage/RageBot.hpp'
$path = Join-Path -Path $Root -ChildPath $rel

if ((Test-Path -LiteralPath $path) -and -not $NoBackup) {
    $lines = (Get-Content -LiteralPath $path).Count
    Copy-Item -LiteralPath $path -Destination ($path + '.damaged') -Force
    Write-Host ("backed up current file ({0} lines) to RageBot.hpp.damaged" -f $lines)
}

$body = @'
#pragma once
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
#include <cstdint>
#include <cstring>
#include <vector>

namespace rage {

// Two rules this file follows, both learned the hard way:
//   * no anonymous namespace. State lives in inline globals so the menu and the
//     tick share one g_status / g_enemies instead of one copy per translation
//     unit (an ODR violation that made Status() read a variable Tick never wrote).
//   * the BSP is optional. occlusion::Visible() returns false for every pair
//     when geometry is unloaded, so it can only ever adjust a shot, never veto
//     one - otherwise nothing fires on a machine without BSP data.

constexpr float kPi  = 3.14159265358979323846f;
constexpr float kDeg = kPi / 180.f;
constexpr float kRad = 180.f / kPi;

struct Vec3 { float x, y, z; };

inline Vec3 Add(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 Sub(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 Mul(const Vec3& a, float s)        { return {a.x * s, a.y * s, a.z * s}; }
inline float Dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float Len(const Vec3& a)                { return std::sqrt(Dot(a, a)); }
inline float Dist(const Vec3& a, const Vec3& b){ return Len(Sub(a, b)); }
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
inline float Wrap180(float a) {
    while (a >  180.f) a -= 360.f;
    while (a < -180.f) a += 360.f;
    return a;
}
inline void AnglesTo(const Vec3& from, const Vec3& to, float& pitch, float& yaw) {
    const Vec3 d = Sub(to, from);
    const float flat = std::sqrt(d.x * d.x + d.y * d.y);
    pitch = std::atan2(-d.z, flat) * kRad;
    yaw   = std::atan2(d.y, d.x) * kRad;
}
inline Vec3 Forward(float pitch, float yaw) {
    const float cp = std::cos(pitch * kDeg), sp = std::sin(pitch * kDeg);
    const float cy = std::cos(yaw * kDeg),   sy = std::sin(yaw * kDeg);
    return {cp * cy, cp * sy, -sp};
}

// Shared player rig. Stable across the models the game uses for players.
enum Bone : int {
    BonePelvis = 1, BoneSpine0 = 2, BoneSpine1 = 3, BoneSpine2 = 4,
    BoneNeck = 6, BoneHead = 7, BoneClavicleL = 8, BoneClavicleR = 12, BoneChest = 23,
};

// ---------------------------------------------------------------------------
// shared state (inline: one definition across every translation unit)
// ---------------------------------------------------------------------------
struct Enemy {
    uintptr_t pawn = 0;
    int       index = 0;
    int       team = 0;
    int       health = 0;
    int       armor = 0;
    Vec3      eye{};
    Vec3      origin{};
    uintptr_t bones = 0;
    int       boneCount = 0;
    float     yaw = 0.f;
};

struct ShotRecord {
    uintptr_t pawn = 0;
    int       index = 0;
    int       healthBefore = 0;
    unsigned long long firedAt = 0;
};

struct HistorySample { Vec3 head{}; unsigned long long at = 0; };

struct PlayerState {
    std::array<HistorySample, 32> history{};
    std::size_t writeIndex = 0;
    int bruteIndex = 0;
    int misses = 0;
    unsigned long long missedAt = 0;
};

struct AimPoint { Vec3 point{}; float radius = 0.f; std::uint32_t box = 0; };

struct Solution {
    Enemy* enemy = nullptr;
    Vec3   point{};
    float  damage = 0.f;
    float  hitchance = 0.f;
    bool   wallbang = false;
    float  score = 0.f;
};

inline std::vector<Enemy> g_enemies;
inline std::vector<PlayerState> g_states(65);
inline ShotRecord g_pendingShot{};
inline std::atomic<const char*> g_status{"Rage: off"};
inline std::atomic<float> g_currentYaw{0.f};
inline std::atomic<int>   g_targetCount{0};
inline std::atomic<bool>  g_holding{false};
inline std::atomic<bool>  g_occlusionReady{true};

// Keyed on the entity index, never on team: two enemies on one team must not
// share a brute set or a backtrack ring.
inline PlayerState& StateOf(int index) {
    if (index < 0 || index >= int(g_states.size())) index = 0;
    return g_states[std::size_t(index)];
}

// ---------------------------------------------------------------------------
// reading the game
// ---------------------------------------------------------------------------
// CTransform stride 0x20, m_vPosition at +0x00; array pointer at
// m_modelState + 0x80, count at +0x94.
inline bool ReadArray(const runtime_offsets::Snapshot& o, uintptr_t pawn,
                      uintptr_t& bones, int& count) {
    const auto scene = o.OptionalField("C_BaseEntity::m_pGameSceneNode");
    if (!scene) return false;
    uintptr_t skel = 0;
    if (!local_memory::Read(pawn + scene, &skel, sizeof(skel)) || skel < 0x10000) return false;
    const uintptr_t modelState = o.OptionalField("CSkeletonInstance::m_modelState");
    const uintptr_t base = modelState ? modelState : 0x140;
    if (!local_memory::Read(skel + base + 0x80, &bones, sizeof(bones)) || bones < 0x10000) return false;
    std::uint16_t n = 0;
    if (!local_memory::Read(skel + base + 0x94, &n, sizeof(n)) || n == 0 || n > 256) n = 128;
    count = int(n);
    return true;
}

inline bool BonePos(uintptr_t bones, int count, int index, Vec3& out) {
    if (index < 0 || index >= count) return false;
    return local_memory::Read(bones + std::size_t(index) * 0x20, &out, sizeof(out)) && Fin(out);
}

inline bool EyePosition(const runtime_offsets::Snapshot& o, uintptr_t pawn, Vec3& eye) {
    const auto scene  = o.OptionalField("C_BaseEntity::m_pGameSceneNode");
    const auto origin = o.OptionalField("CGameSceneNode::m_vecAbsOrigin");
    const auto view   = o.OptionalField("C_BaseModelEntity::m_vecViewOffset");
    if (!scene || !origin) return false;
    uintptr_t node = 0;
    Vec3 base{}, offset{};
    if (!local_memory::Read(pawn + scene, &node, sizeof(node)) || !node) return false;
    if (!local_memory::Read(node + origin, &base, sizeof(base)) || !Fin(base)) return false;
    if (view && local_memory::Read(pawn + view, &offset, sizeof(offset)) && Fin(offset))
        base = Add(base, offset);
    else
        base.z += 64.f;
    eye = base;
    return true;
}

inline uintptr_t LocalPawn(const runtime_offsets::Snapshot& o) {
    const auto slot = o.globals.find("dwLocalPlayerPawn");
    if (slot == o.globals.end()) return 0;
    uintptr_t pawn = 0;
    return local_memory::Read(o.client + slot->second, &pawn, sizeof(pawn)) ? pawn : 0;
}

// CGameEntitySystem chunk table at +0x10, 512 slots per chunk, 0x70 stride.
inline uintptr_t EntityFromIndex(uintptr_t list, int index) {
    if (!list || index <= 0) return 0;
    constexpr uintptr_t chunks = 0x10, chunkShift = 9, chunkMask = 0x1FF, stride = 0x70;
    uintptr_t chunk = 0;
    if (!local_memory::Read(list + chunks + sizeof(uintptr_t) * std::size_t(index >> chunkShift),
                            &chunk, sizeof(chunk)) || !chunk) return 0;
    uintptr_t entity = 0;
    if (!local_memory::Read(chunk + stride * (index & chunkMask), &entity, sizeof(entity))) return 0;
    return entity > 0x10000 ? entity : 0;
}

// __try lives in its own function: MSVC refuses __try in a frame that needs
// object unwinding (C2712), and Tick has destructible locals.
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
// damage + hitchance
// ---------------------------------------------------------------------------
inline float WeaponDamage(int index) {
    switch (index) {
    case 1:  return 63.f;   // Desert Eagle
    case 4:  return 30.f;   // Glock-18
    case 7:  return 36.f;   // AK-47
    case 8:  return 28.f;   // AUG
    case 9:  return 115.f;  // AWP
    case 10: return 30.f;   // FAMAS
    case 13: return 30.f;   // Galil AR
    case 16: return 33.f;   // M4A4
    case 24: return 35.f;   // UMP-45
    case 25: return 26.f;   // XM1014
    case 33: return 29.f;   // MAC-10
    case 34: return 26.f;   // MP9
    case 38: return 35.f;   // SCAR-20
    case 39: return 30.f;   // SG 553
    case 40: return 88.f;   // SSG 08
    case 60: return 33.f;   // M4A1-S
    case 61: return 35.f;   // USP-S
    default: return 30.f;
    }
}

inline float HitboxMultiplier(std::uint32_t box) {
    if (box & HitboxHead)    return 4.0f;
    if (box & HitboxNeck)    return 3.2f;
    if (box & HitboxChest)   return 1.15f;
    if (box & HitboxStomach) return 1.05f;
    return .85f;
}

inline float EstimateDamage(float base, std::uint32_t box, float distance,
                            bool armor, bool throughWall) {
    float damage = base * HitboxMultiplier(box);
    damage *= std::pow(.985f, distance / 20.f);
    if (armor) damage *= .775f;
    if (throughWall) damage *= std::max(.1f, settings.wallbangScale);
    return damage;
}

// Deterministic cone sampling: identical inputs always give the same
// percentage, so a trigger on a threshold never oscillates.
inline float HitChance(const Vec3& eye, const Vec3& centre, float radius,
                       float coneDeg, int samples) {
    const float distance = Dist(eye, centre);
    if (distance < 1.f) return 100.f;
    if (coneDeg <= .01f) return 100.f;
    if (radius <= 0.f) return 0.f;

    float pitch = 0.f, yaw = 0.f;
    AnglesTo(eye, centre, pitch, yaw);
    const Vec3 forward = Forward(pitch, yaw);
    const Vec3 upRef = std::fabs(forward.z) < .98f ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
    const Vec3 right = Norm(Cross(forward, upRef));
    const Vec3 up    = Norm(Cross(right, forward));

    std::uint32_t rng = 0x9E3779B9u ^ std::uint32_t(samples * 7919);
    int inside = 0;
    for (int i = 0; i < samples; ++i) {
        rng = rng * 1664525u + 1013904223u;
        const float u = float(rng >> 8) / float(1 << 24);
        rng = rng * 1664525u + 1013904223u;
        const float v = float(rng >> 8) / float(1 << 24);
        const float r = coneDeg * std::sqrt(u);
        const float a = v * 2.f * kPi;
        const Vec3 dir = Norm(Add(forward, Add(Mul(right, std::cos(a) * r * kDeg),
                                               Mul(up,    std::sin(a) * r * kDeg))));
        const Vec3 hit = Add(eye, Mul(dir, distance));
        if (Dist(hit, centre) <= radius) ++inside;
    }
    return 100.f * float(inside) / float(samples);
}

// ---------------------------------------------------------------------------
// resolver
// ---------------------------------------------------------------------------
// The shoulder vector gives model yaw even when the networked angles are
// desynced, so comparing it to m_angEyeAngles recovers the delta in use.
inline bool ModelYaw(uintptr_t bones, int count, float& yaw) {
    Vec3 left{}, right{};
    if (!BonePos(bones, count, BoneClavicleL, left) ||
        !BonePos(bones, count, BoneClavicleR, right)) return false;
    const Vec3 across = Sub(right, left);
    if (Len(across) < 1.f) return false;
    yaw = std::atan2(across.x, -across.y) * kRad;
    return std::isfinite(yaw);
}

inline float ResolvedDelta(const runtime_offsets::Snapshot& o, const Enemy& enemy,
                           PlayerState& state) {
    if (!settings.resolver) return 0.f;

    float estimate = 0.f;
    bool haveEstimate = false;
    float modelYaw = 0.f;
    if (ModelYaw(enemy.bones, enemy.boneCount, modelYaw)) {
        const auto eyeAngles = o.OptionalField("C_CSPlayerPawn::m_angEyeAngles");
        if (eyeAngles) {
            float angles[3]{};
            if (local_memory::Read(enemy.pawn + eyeAngles, angles, sizeof(angles))) {
                estimate = Wrap180(modelYaw - angles[1]);
                haveEstimate = std::isfinite(estimate) &&
                    std::fabs(estimate) < settings.desyncLimit + 12.f;
            }
        }
    }

    static constexpr float kBrute[] = {0.f, 29.f, -29.f, 58.f, -58.f};
    if (settings.resolverMode == ResolveBrute)    return kBrute[state.bruteIndex % 5];
    if (settings.resolverMode == ResolveEstimate) return haveEstimate ? estimate : 0.f;
    if (state.misses >= 2)                        return kBrute[state.bruteIndex % 5];
    return haveEstimate ? estimate : kBrute[state.bruteIndex % 5];
}

inline Vec3 ApplyResolver(const Vec3& origin, const Vec3& point, float deltaDeg) {
    if (std::fabs(deltaDeg) < .5f) return point;
    const Vec3 rel = Sub(point, origin);
    const float c = std::cos(deltaDeg * kDeg), s = std::sin(deltaDeg * kDeg);
    return Add(origin, Vec3{rel.x * c - rel.y * s, rel.x * s + rel.y * c, rel.z});
}

// ---------------------------------------------------------------------------
// backtrack
// ---------------------------------------------------------------------------
inline void RecordHistory(Enemy& enemy, PlayerState& state, unsigned long long now) {
    Vec3 head{};
    if (!BonePos(enemy.bones, enemy.boneCount, BoneHead, head)) return;
    state.history[state.writeIndex % state.history.size()] = HistorySample{head, now};
    ++state.writeIndex;
}

inline bool BacktrackPoint(const PlayerState& state, unsigned long long now,
                           float windowMs, Vec3& out) {
    if (!settings.backtrack || windowMs <= 0.f) return false;
    const unsigned long long window = (unsigned long long)windowMs;
    float bestAge = 1e9f;
    bool found = false;
    for (const auto& sample : state.history) {
        if (sample.at == 0) continue;
        const unsigned long long age = now > sample.at ? now - sample.at : 0;
        if (age > window) continue;
        if (float(age) < bestAge) { bestAge = float(age); out = sample.head; found = true; }
    }
    return found;
}

// ---------------------------------------------------------------------------
// aim points
// ---------------------------------------------------------------------------
inline void CollectAimPoints(const Enemy& enemy, std::vector<AimPoint>& out) {
    out.clear();
    auto add = [&](int bone, float radius, std::uint32_t box) {
        if (!(settings.hitboxes & box)) return;
        Vec3 pos{};
        if (BonePos(enemy.bones, enemy.boneCount, bone, pos))
            out.push_back(AimPoint{pos, radius, box});
    };
    add(BoneHead,    5.5f, HitboxHead);
    add(BoneNeck,    4.0f, HitboxNeck);
    add(BoneChest,   9.0f, HitboxChest);
    add(BoneSpine2,  9.0f, HitboxChest);
    add(BoneSpine1,  8.5f, HitboxStomach);
    add(BonePelvis,  8.0f, HitboxPelvis);
}

// Points on the hitbox sphere as seen from the eye. Multi-point only shifts
// where the write lands; the server hitbox is authoritative.
inline void MultiPoints(const Vec3& eye, const Vec3& centre, float radius,
                        int count, float scale, std::vector<Vec3>& out) {
    out.clear();
    out.push_back(centre);
    if (count <= 1) return;
    const Vec3 forward = Norm(Sub(centre, eye));
    const Vec3 upRef = std::fabs(forward.z) < .98f ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
    const Vec3 right = Norm(Cross(forward, upRef));
    const Vec3 up    = Norm(Cross(right, forward));
    const float r = radius * std::clamp(scale, .1f, 1.f);
    const int ring = std::clamp(count - 1, 1, 4);
    for (int i = 0; i < ring; ++i) {
        const float a = 2.f * kPi * float(i) / float(ring);
        out.push_back(Add(centre, Add(Mul(right, std::cos(a) * r), Mul(up, std::sin(a) * r))));
    }
}

// ---------------------------------------------------------------------------
// weapon and buttons
// ---------------------------------------------------------------------------
inline int ActiveWeaponIndex(const runtime_offsets::Snapshot& o, uintptr_t pawn) {
    const auto services = o.OptionalField("C_CSPlayerPawnBase::m_pWeaponServices");
    const auto active   = o.OptionalField("CPlayer_WeaponServices::m_hActiveWeapon");
    const auto item     = o.OptionalField("C_EconEntity::m_iItemDefinitionIndex");
    if (!services || !active || !item) return 0;
    uintptr_t svc = 0;
    if (!local_memory::Read(pawn + services, &svc, sizeof(svc)) || !svc) return 0;
    std::uint32_t handle = 0;
    if (!local_memory::Read(svc + active, &handle, sizeof(handle)) || !handle) return 0;
    const auto list = o.globals.find("dwEntityList");
    if (list == o.globals.end()) return 0;
    uintptr_t entityList = 0;
    if (!local_memory::Read(o.client + list->second, &entityList, sizeof(entityList))) return 0;
    const uintptr_t weapon = EntityFromIndex(entityList, int(handle & 0x1FFF));
    if (!weapon) return 0;
    int index = 0;
    return local_memory::Read(weapon + item, &index, sizeof(index)) ? index : 0;
}

inline void SetAttack(const runtime_offsets::Snapshot& o, bool down) {
    const auto slot = o.globals.find("dwForceAttack");
    if (slot == o.globals.end()) return;
    const int value = down ? settings.pressValue : settings.releaseValue;
    local_memory::Write(o.client + slot->second, &value, sizeof(value));
}

inline bool Scoped(const runtime_offsets::Snapshot& o, uintptr_t pawn) {
    const auto field = o.OptionalField("C_CSPlayerPawn::m_bIsScoped");
    if (!field) return false;
    std::uint8_t value = 0;
    return local_memory::Read(pawn + field, &value, sizeof(value)) && value != 0;
}

inline void SetScoped(const runtime_offsets::Snapshot& o, bool scoped) {
    const auto slot = o.globals.find("dwForceAttack2");
    if (slot == o.globals.end()) return;
    const int value = scoped ? 65537 : 256;
    local_memory::Write(o.client + slot->second, &value, sizeof(value));
}

inline bool OnGround(const runtime_offsets::Snapshot& o, uintptr_t pawn) {
    const auto field = o.OptionalField("C_BaseEntity::m_fFlags");
    if (!field) return true;
    std::uint32_t flags = 0;
    if (!local_memory::Read(pawn + field, &flags, sizeof(flags))) return true;
    return (flags & 1u) != 0;
}

// ---------------------------------------------------------------------------
// collection
// ---------------------------------------------------------------------------
inline void Collect(const runtime_offsets::Snapshot& o, uintptr_t local, int localTeam,
                    const Vec3& eye, float fov, float maxDistanceMetres) {
    g_enemies.clear();
    const auto list = o.globals.find("dwEntityList");
    if (list == o.globals.end()) return;
    uintptr_t entityList = 0;
    if (!local_memory::Read(o.client + list->second, &entityList, sizeof(entityList))) return;

    const auto health = o.OptionalField("C_BaseEntity::m_iHealth");
    const auto team   = o.OptionalField("C_BaseEntity::m_iTeamNum");
    const auto armor  = o.OptionalField("C_AssemblyResolved::m_ArmorValue");
    if (!health || !team) return;

    const unsigned long long now = GetTickCount64();
    const float maxDistance = maxDistanceMetres * 39.37f;   // metres to units

    for (int index = 1; index <= 64; ++index) {
        const uintptr_t pawn = EntityFromIndex(entityList, index);
        if (!pawn || pawn == local) continue;
        int hp = 0;
        if (!local_memory::Read(pawn + health, &hp, sizeof(hp)) || hp <= 0 || hp > 100) continue;
        std::uint8_t pawnTeam = 0;
        if (!local_memory::Read(pawn + team, &pawnTeam, sizeof(pawnTeam))) continue;
        if (pawnTeam != 2 && pawnTeam != 3) continue;
        if (int(pawnTeam) == localTeam) continue;

        Enemy enemy{};
        enemy.pawn = pawn;
        enemy.index = index;
        enemy.team = int(pawnTeam);
        enemy.health = hp;
        if (armor) local_memory::Read(pawn + armor, &enemy.armor, sizeof(enemy.armor));
        if (!ReadArray(o, pawn, enemy.bones, enemy.boneCount)) continue;
        Vec3 head{};
        if (!BonePos(enemy.bones, enemy.boneCount, BoneHead, head)) continue;
        if (!EyePosition(o, pawn, enemy.eye)) continue;
        enemy.origin = Sub(head, Vec3{0, 0, 6.f});

        if (fov < 179.5f) {
            float pitch = 0.f, yaw = 0.f;
            AnglesTo(eye, head, pitch, yaw);
            const auto viewAngles = o.globals.find("dwViewAngles");
            float current[3]{};
            if (viewAngles != o.globals.end() &&
                local_memory::Read(o.client + viewAngles->second, current, sizeof(current)) &&
                std::fabs(Wrap180(yaw - current[1])) > fov) continue;
        }
        if (Dist(eye, head) > maxDistance) continue;

        PlayerState& state = StateOf(index);
        RecordHistory(enemy, state, now);
        enemy.yaw = ResolvedDelta(o, enemy, state);
        g_enemies.push_back(enemy);
    }
    g_targetCount.store(int(g_enemies.size()), std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------
// solve
// ---------------------------------------------------------------------------
inline bool Solve(const Vec3& eye, float weaponDamage, Solution& best) {
    best = Solution{};
    const unsigned long long now = GetTickCount64();
    std::vector<AimPoint> points;
    std::vector<Vec3> samples;

    for (auto& enemy : g_enemies) {
        PlayerState& state = StateOf(enemy.index);
        CollectAimPoints(enemy, points);

        Vec3 backtrack{};
        const bool hasBacktrack = BacktrackPoint(state, now, settings.backtrackMs, backtrack);

        for (const AimPoint& candidate : points) {
            Vec3 centre = ApplyResolver(enemy.origin, candidate.point, enemy.yaw);
            if (candidate.box == HitboxHead && hasBacktrack)
                centre = ApplyResolver(enemy.origin, backtrack, enemy.yaw);

            MultiPoints(eye, centre, candidate.radius, settings.multipoint,
                        settings.multipointScale, samples);

            for (const Vec3& sample : samples) {
                const float distance = Dist(eye, sample);
                bool wallbang = false;
                // Occlusion adjusts, never vetoes. Without BSP every ray reads
                // blocked, which used to reject every candidate and leave Rage
                // permanently idle.
                if (!g_occlusionReady.load(std::memory_order_relaxed) ||
                    !OcclusionBlocked(eye, sample, enemy.pawn)) {
                    // visible, or occlusion unavailable
                } else if (settings.wallbang) {
                    wallbang = true;
                } else {
                    continue;
                }

                const float damage = EstimateDamage(weaponDamage, candidate.box, distance,
                                                   enemy.armor > 0, wallbang);
                if (damage < settings.minDamage) continue;

                const float hitchance = HitChance(eye, sample, candidate.radius,
                                                 settings.spreadDeg, 48);
                if (hitchance < settings.minHitchance) continue;

                float score = damage * (hitchance / 100.f);
                if (settings.preferHead && candidate.box == HitboxHead) score *= 1.6f;
                if (wallbang) score *= .7f;
                if (best.enemy && score <= best.score) continue;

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

inline void AimAt(const runtime_offsets::Snapshot& o, const Vec3& eye, const Vec3& point) {
    const auto slot = o.globals.find("dwViewAngles");
    if (slot == o.globals.end()) return;
    float pitch = 0.f, yaw = 0.f;
    AnglesTo(eye, point, pitch, yaw);
    const float angles[3] = {pitch, yaw, 0.f};
    local_memory::Write(o.client + slot->second, angles, sizeof(angles));
}

// ---------------------------------------------------------------------------
// anti-aim
// ---------------------------------------------------------------------------
inline float AntiAimYaw(const runtime_offsets::Snapshot& o, const Vec3& eye) {
    const auto slot = o.globals.find("dwViewAngles");
    float current[3]{};
    if (slot == o.globals.end() ||
        !local_memory::Read(o.client + slot->second, current, sizeof(current))) return 0.f;

    float base = current[1] + 180.f;
    switch (settings.yawBase) {
    case YawView:  base = current[1]; break;
    case YawLeft:  base = current[1] + 90.f; break;
    case YawRight: base = current[1] - 90.f; break;
    case YawAtTarget: {
        float bestDistance = 1e9f;
        for (const auto& enemy : g_enemies) {
            const float distance = Dist(eye, enemy.eye);
            if (distance >= bestDistance) continue;
            float pitch = 0.f, yaw = 0.f;
            AnglesTo(eye, enemy.eye, pitch, yaw);
            base = yaw + 180.f;
            bestDistance = distance;
        }
        break;
    }
    default: break;
    }

    base += settings.yawOffset;
    if (settings.jitterRange > 0.f) {
        const float phase = float(GetTickCount64() % 2000) / 2000.f * 2.f * kPi;
        base += std::sin(phase) * settings.jitterRange;
    }
    return Wrap180(base);
}

inline void ApplyAntiAim(const runtime_offsets::Snapshot& o, const Vec3& eye) {
    if (!settings.antiAim) return;
    const auto slot = o.globals.find("dwViewAngles");
    if (slot == o.globals.end()) return;

    float current[3]{};
    if (!local_memory::Read(o.client + slot->second, current, sizeof(current))) return;

    float pitch = current[0];
    switch (settings.pitchMode) {
    case PitchDown: pitch =  settings.pitchValue; break;
    case PitchUp:   pitch = -settings.pitchValue; break;
    case PitchZero: pitch = 0.f; break;
    case PitchFake: pitch = 89.f; break;
    default: break;
    }

    const float yaw = AntiAimYaw(o, eye);
    const float angles[3] = {pitch, yaw, 0.f};
    local_memory::Write(o.client + slot->second, angles, sizeof(angles));
    g_currentYaw.store(std::fabs(Wrap180(yaw)), std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------
// shot bookkeeping
// ---------------------------------------------------------------------------
// A shot with no health change is a miss: advance that player's brute index so
// the hybrid resolver rotates on the next attempt.
inline void TrackShotResult(const runtime_offsets::Snapshot& o) {
    if (!g_pendingShot.pawn) return;
    const unsigned long long now = GetTickCount64();
    if (now - g_pendingShot.firedAt < 60) return;

    const auto health = o.OptionalField("C_BaseEntity::m_iHealth");
    int current = 0;
    if (!health || !local_memory::Read(g_pendingShot.pawn + health, &current, sizeof(current))) {
        g_pendingShot = {};
        return;
    }
    if (current == g_pendingShot.healthBefore) {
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
// Self-contained key poll so the bind works with the menu closed.
inline int VkFor(int key) {
    if (key >= ImGuiKey_A && key <= ImGuiKey_Z)
        return 0x41 + (key - int(ImGuiKey_A));
    if (key >= ImGuiKey_0 && key <= ImGuiKey_9)
        return 0x30 + (key - int(ImGuiKey_0));
    if (key >= ImGuiKey_F1 && key <= ImGuiKey_F12)
        return 0x70 + (key - int(ImGuiKey_F1));
    switch (key) {
    case ImGuiKey_MouseLeft:   return 0x01;
    case ImGuiKey_MouseRight:  return 0x02;
    case ImGuiKey_MouseMiddle: return 0x04;
    case ImGuiKey_MouseX1:     return 0x05;
    case ImGuiKey_MouseX2:     return 0x06;
    case ImGuiKey_Space:       return 0x20;
    case ImGuiKey_Tab:         return 0x09;
    case ImGuiKey_CapsLock:    return 0x14;
    case ImGuiKey_LeftShift:   return 0xA0;
    case ImGuiKey_RightShift:  return 0xA1;
    case ImGuiKey_LeftCtrl:    return 0xA2;
    case ImGuiKey_RightCtrl:   return 0xA3;
    case ImGuiKey_LeftAlt:     return 0xA4;
    case ImGuiKey_RightAlt:    return 0xA5;
    default:                   return 0;
    }
}

inline bool KeyDownNow(int key) {
    const int vk = VkFor(key);
    return vk != 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
}

// ---------------------------------------------------------------------------
// public
// ---------------------------------------------------------------------------
inline void SetEnabled(bool enabled) { settings.enabled = enabled; }
inline void SetHolding(bool holding) { g_holding.store(holding, std::memory_order_relaxed); }
inline const char* Status() { return g_status.load(std::memory_order_relaxed); }
inline int TargetCount() { return g_targetCount.load(std::memory_order_relaxed); }
inline float CurrentYaw() { return g_currentYaw.load(std::memory_order_relaxed); }
inline bool OcclusionAvailable() { return g_occlusionReady.load(std::memory_order_relaxed); }

// Called once per frame. Self-contained: reads settings, polls the bind key,
// collects, solves, aims, fires, and applies anti-aim.
inline void Tick() {
    if (runtime_diagnostics::Bypassed()) return;

    const auto o = runtime_offsets::Current();
    if (!o || !o->client ||
        o->client != reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll"))) {
        g_status = "Rage: waiting for schema";
        return;
    }
    const uintptr_t local = LocalPawn(*o);
    if (!local) { g_status = "Rage: no local pawn"; g_enemies.clear(); return; }

    TrackShotResult(*o);

    const auto teamField = o->OptionalField("C_BaseEntity::m_iTeamNum");
    std::uint8_t localTeam = 0;
    if (teamField) local_memory::Read(local + teamField, &localTeam, sizeof(localTeam));

    Vec3 eye{};
    if (!EyePosition(*o, local, eye)) { g_status = "Rage: eye unresolved"; return; }

    // A point is visible from itself, so a degenerate ray is the readiness
    // test for the BSP. If it fails, occlusion is treated as unavailable.
    g_occlusionReady.store(OcclusionReady(eye, local), std::memory_order_relaxed);

    Collect(*o, local, int(localTeam), eye, settings.fov, settings.maxDistance);

    const bool held = g_holding.load(std::memory_order_relaxed) || KeyDownNow(settings.key);

    // Mode 1 latches on the press edge. The old expression (mode == 1 || held)
    // made toggle mode permanently on.
    static bool toggleLatched = false;
    static bool keyWasDown = false;
    if (settings.mode == 1) {
        if (held && !keyWasDown) toggleLatched = !toggleLatched;
        keyWasDown = held;
    }
    const bool active = settings.enabled && (settings.mode == 1 ? toggleLatched : held);

    if (!active) {
        g_status = settings.enabled ? "Rage: armed" : "Rage: off";
        if (settings.autofire) SetAttack(*o, false);
        if (settings.antiAim) ApplyAntiAim(*o, eye);
        return;
    }

    if (settings.autoscope && !Scoped(*o, local)) SetScoped(*o, true);

    Solution best{};
    if (!Solve(eye, WeaponDamage(ActiveWeaponIndex(*o, local)), best)) {
        g_status = g_occlusionReady.load(std::memory_order_relaxed)
                       ? "Rage: no valid target"
                       : "Rage: no valid target (occlusion off)";
        if (settings.autofire) SetAttack(*o, false);
        if (settings.antiAim) ApplyAntiAim(*o, eye);
        return;
    }

    AimAt(*o, eye, best.point);
    g_status = best.wallbang ? "Rage: firing (wallbang)" : "Rage: firing";

    if (settings.autofire) {
        if (!settings.autostop || OnGround(*o, local)) {
            g_pendingShot = ShotRecord{best.enemy->pawn, best.enemy->index,
                                       best.enemy->health, GetTickCount64()};
            SetAttack(*o, true);
        }
    }

    // Anti-aim last, so it owns the angle once the shot is already pressed.
    if (settings.antiAim && (settings.aaActiveWhenFiring || !settings.autofire))
        ApplyAntiAim(*o, eye);
}

inline void Release() {
    const auto o = runtime_offsets::Current();
    if (o && o->client) SetAttack(*o, false);
    g_pendingShot = {};
}

} // namespace rage
'@

[System.IO.File]::WriteAllText($path, $body, (New-Object System.Text.UTF8Encoding($false)))
$written = [System.IO.File]::ReadAllText($path)
$lineCount = ($written -split "`n").Count
Write-Host ("wrote {0}: {1} bytes, {2} lines" -f $rel, (Get-Item $path).Length, $lineCount) -ForegroundColor Green
