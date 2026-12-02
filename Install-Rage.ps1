#Requires -Version 5.1
<#
.SYNOPSIS
    Installs the Rage tab into Arctic-CS2.

.PARAMETER Root
    Project folder containing src/. Defaults to the script's own folder, then
    to the current directory.

.PARAMETER DryRun
    Report only, write nothing.

.PARAMETER Report
    Print where every anchor lives, then exit. Writes nothing.

.EXAMPLE
    .\Install-Rage.ps1 -Report
    .\Install-Rage.ps1 -DryRun
    .\Install-Rage.ps1
    .\Install-Rage.ps1 -Root "C:\Users\Owner\Documents\Cheating\Arctic-CS2"
#>
[CmdletBinding()]
param(
    [string]$Root = '',
    [switch]$DryRun,
    [switch]$Report
)

$ErrorActionPreference = 'Stop'

# ---------------------------------------------------------------------------
# resolve the project root without ever passing an empty -Path
# ---------------------------------------------------------------------------
if ([string]::IsNullOrWhiteSpace($Root)) {
    if (-not [string]::IsNullOrWhiteSpace($PSScriptRoot)) {
        $Root = $PSScriptRoot
    } elseif (-not [string]::IsNullOrWhiteSpace($MyInvocation.MyCommand.Path)) {
        $Root = Split-Path -Path $MyInvocation.MyCommand.Path -Parent
    } else {
        $Root = (Get-Location).Path
    }
}
$resolved = Resolve-Path -Path $Root -ErrorAction SilentlyContinue
if (-not $resolved) { throw "Root folder not found: '$Root'" }
$Root = $resolved.Path.TrimEnd('\', '/')
Write-Host "Root: $Root"

if (-not (Test-Path -Path (Join-Path -Path $Root -ChildPath 'src'))) {
    throw "No src\ folder under '$Root'. Pass -Root with the project folder."
}

function Get-Text {
    param([string]$File)
    $path = Join-Path -Path $Root -ChildPath $File
    if (-not (Test-Path -LiteralPath $path)) { return $null }
    return [System.IO.File]::ReadAllText($path)
}

function Save-Text {
    param([string]$File, [string]$Text)
    $path = Join-Path -Path $Root -ChildPath $File
    $dir = Split-Path -Path $path -Parent
    if (-not (Test-Path -LiteralPath $dir)) {
        New-Item -ItemType Directory -Path $dir -Force | Out-Null
    }
    if (Test-Path -LiteralPath $path) {
        Copy-Item -LiteralPath $path -Destination ($path + '.bak') -Force
    }
    [System.IO.File]::WriteAllText($path, $Text, (New-Object System.Text.UTF8Encoding($false)))
}

function New-Result {
    param([string]$Name, [string]$Status, [string]$Detail)
    return [pscustomobject]@{ Patch = $Name; Status = $Status; Detail = $Detail }
}

# Replacement is either a literal string or a scriptblock receiving the Match.
function Set-Patch {
    param(
        [string]$Name,
        [string]$File,
        [string]$Pattern,
        [object]$Replacement
    )
    $text = Get-Text $File
    if ($null -eq $text) { return (New-Result $Name 'SKIP' "missing $File") }

    $rx = [regex]::new($Pattern, [System.Text.RegularExpressions.RegexOptions]::Singleline)
    $count = $rx.Matches($text).Count
    if ($count -eq 0) { return (New-Result $Name 'SKIP' 'anchor not found') }
    if ($count -gt 1) { return (New-Result $Name 'SKIP' "$count matches, ambiguous") }

    if ($Replacement -is [scriptblock]) {
        $evaluator = [System.Text.RegularExpressions.MatchEvaluator]$Replacement.GetNewClosure()
    } else {
        $literal = [string]$Replacement
        $evaluator = [System.Text.RegularExpressions.MatchEvaluator]{
            param($m) $literal
        }.GetNewClosure()
    }

    $result = $rx.Replace($text, $evaluator, 1)
    if ($result -eq $text) { return (New-Result $Name 'SKIP' 'no change') }
    if (-not $DryRun) { Save-Text $File $result }
    $detail = if ($DryRun) { "would edit $File" } else { "edited $File" }
    return (New-Result $Name 'OK' $detail)
}

# ---------------------------------------------------------------------------
# anchor census
# ---------------------------------------------------------------------------
function Show-Anchors {
    $needles = @(
        'tabs\s*\[\s*\]\s*=',
        'constexpr const char\* descriptions\[\]',
        'const char\* pages\[\]',
        'constexpr int pages\[\]',
        'activeTab == 6',
        'arctic_settings::Render\(',
        'static constexpr MenuSearchDefinition',
        'Prevent AFK Kick',
        'miscCameraFov',
        'category\s*\('
    )
    Write-Host "`n=== anchor census ==="
    $files = Get-ChildItem -Path (Join-Path -Path $Root -ChildPath 'src') `
                           -Recurse -Include *.hpp, *.h, *.cpp -File |
             Where-Object { $_.FullName -notmatch '\\third_party\\' }
    foreach ($file in $files) {
        $text = [System.IO.File]::ReadAllText($file.FullName)
        foreach ($pattern in $needles) {
            foreach ($m in [regex]::Matches($text, $pattern)) {
                $line = ($text.Substring(0, $m.Index) -split "`n").Count
                $rel = $file.FullName.Substring($Root.Length).TrimStart('\')
                Write-Host ("  {0}:{1}  {2}" -f $rel, $line, $m.Value.Trim())
            }
        }
    }
    Write-Host "`nRage must be tab index 7. Confirm the sidebar category table shows a"
    Write-Host "7th entry, or sidebar.category(7) reads out of bounds."
}

if ($Report) { Show-Anchors; return }

# ---------------------------------------------------------------------------
# 1. new headers
# ---------------------------------------------------------------------------
Write-Host "`n=== writing src\rage ==="

$rageSettings = @'
#pragma once
#include "imgui.h"
#include <cstdint>
#include <cstring>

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
    int           multipoint  = 3;              // 1..5 samples per hitbox
    float         multipointScale = .55f;
    float         minDamage   = 30.f;
    float         minHitchance = 55.f;

    // penetration
    bool  wallbang      = false;
    float wallbangScale = .45f;

    // shooting
    bool  autofire      = true;
    bool  autoscope     = true;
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
    int   yawBase     = YawBack;
    float yawOffset   = 0.f;
    float jitterRange = 25.f;
    int   pitchMode   = PitchDown;
    float pitchValue  = 89.f;
    float desyncLimit = 58.f;
    bool  aaActiveWhenFiring = false;
};

inline Settings settings;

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
        {"rage.mode",             0,   1},
        {"rage.resolverMode",     0,   2},
        {"rage.yawBase",          0,   5},
        {"rage.pitchMode",        0,   4},
        {"rage.key", (double)ImGuiKey_NamedKey_BEGIN, (double)ImGuiKey_MouseX2},
    };
    for (const auto& range : ranges)
        if (std::strcmp(key, range.name) == 0) { low = range.lo; high = range.hi; return true; }
    return false;
}

template <class Visitor> inline void Visit(Settings& s, Visitor visit) {
    visit("rage.enabled",             s.enabled);
    visit("rage.key",                 s.key);
    visit("rage.mode",                s.mode);
    visit("rage.fov",                 s.fov);
    visit("rage.maxDistance",         s.maxDistance);
    visit("rage.hitboxes",            s.hitboxes);
    visit("rage.preferHead",          s.preferHead);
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
    visit("rage.yawBase",             s.yawBase);
    visit("rage.yawOffset",           s.yawOffset);
    visit("rage.jitterRange",         s.jitterRange);
    visit("rage.pitchMode",           s.pitchMode);
    visit("rage.pitchValue",          s.pitchValue);
    visit("rage.desyncLimit",         s.desyncLimit);
    visit("rage.aaActiveWhenFiring",  s.aaActiveWhenFiring);
}

} // namespace rage
'@

$rageBot = @'
#pragma once
#include "src/rage/RageSettings.hpp"
#include "src/memory/LocalMemory.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "src/runtime/DiagnosticMode.hpp"
#include "src/visuals/esp/Occlusion.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace rage {
namespace {

constexpr float kPi  = 3.14159265358979323846f;
constexpr float kDeg = kPi / 180.f;
constexpr float kRad = 180.f / kPi;

struct Vec3 { float x, y, z; };

inline Vec3 Add(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 Sub(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 Mul(const Vec3& a, float s)       { return {a.x * s, a.y * s, a.z * s}; }
inline float Dot(const Vec3& a, const Vec3& b){ return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float Len(const Vec3& a)               { return std::sqrt(Dot(a, a)); }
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

// Shared player rig: stable across the models the game uses for players.
enum Bone : int {
    BonePelvis = 1, BoneSpine0 = 2, BoneSpine1 = 3, BoneSpine2 = 4,
    BoneNeck = 6, BoneHead = 7, BoneClavicleL = 8, BoneClavicleR = 12, BoneChest = 23,
};

// CTransform stride 0x20 with m_vPosition at +0x00; the array pointer lives at
// m_modelState + 0x80 and the count at +0x94.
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

std::vector<Enemy> g_enemies;
std::vector<PlayerState> g_states(65);
ShotRecord g_pendingShot{};
std::atomic<const char*> g_status{"Rage: off"};
std::atomic<float> g_currentYaw{0.f};
std::atomic<int>   g_targetCount{0};
std::atomic<bool>  g_holding{false};

// Keyed on the entity index, never on team: two enemies on one team must not
// share a brute set or a history ring.
inline PlayerState& StateOf(int index) {
    if (index < 0 || index >= int(g_states.size())) index = 0;
    return g_states[std::size_t(index)];
}

inline float WeaponDamage(int index) {
    switch (index) {
    case 1:  return 63.f;
    case 4:  return 30.f;
    case 7:  return 36.f;
    case 8:  return 28.f;
    case 9:  return 115.f;
    case 10: return 30.f;
    case 13: return 30.f;
    case 16: return 33.f;
    case 24: return 35.f;
    case 25: return 26.f;
    case 33: return 29.f;
    case 34: return 26.f;
    case 38: return 35.f;
    case 39: return 30.f;
    case 40: return 88.f;
    case 60: return 33.f;
    case 61: return 35.f;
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

// Deterministic cone sampling: the same inputs always produce the same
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

// Shoulder vector gives the model yaw even when networked angles are desynced.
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

    // Hybrid: trust the estimate until two confirmed misses, then rotate.
    if (state.misses >= 2) return kBrute[state.bruteIndex % 5];
    return haveEstimate ? estimate : kBrute[state.bruteIndex % 5];
}

inline Vec3 ApplyResolver(const Vec3& origin, const Vec3& point, float deltaDeg) {
    if (std::fabs(deltaDeg) < .5f) return point;
    const Vec3 rel = Sub(point, origin);
    const float c = std::cos(deltaDeg * kDeg), s = std::sin(deltaDeg * kDeg);
    return Add(origin, Vec3{rel.x * c - rel.y * s, rel.x * s + rel.y * c, rel.z});
}

inline void RecordHistory(Enemy& enemy, PlayerState& state, unsigned long long now) {
    Vec3 head{};
    if (!BonePos(enemy.bones, enemy.boneCount, BoneHead, head)) return;
    state.history[state.writeIndex % state.history.size()] = HistorySample{head, now};
    ++state.writeIndex;
}

// Newest sample inside the window: closest to the state the server still
// accepts for a shot fired now.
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

struct AimPoint { Vec3 point{}; float radius = 0.f; std::uint32_t box = 0; };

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

struct Solution {
    Enemy* enemy = nullptr;
    Vec3   point{};
    float  damage = 0.f;
    float  hitchance = 0.f;
    bool   wallbang = false;
    float  score = 0.f;
};

// Points on the hitbox sphere as seen from the eye. Multi-point only has
// meaning here: it shifts where the write lands, not the server hitbox.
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

inline bool Solve(const runtime_offsets::Snapshot& o, const Vec3& eye, float weaponDamage,
                  Solution& best) {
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
                if (occlusion::Visible({eye.x, eye.y, eye.z}, {sample.x, sample.y, sample.z}, enemy.pawn)) {
                    // visible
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
    (void)o;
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

// A shot that produced no health change is a miss: advance that player's brute
// index so the hybrid resolver rotates next time.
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

} // namespace

inline void SetEnabled(bool enabled) { settings.enabled = enabled; }
inline void SetHolding(bool holding) { g_holding.store(holding, std::memory_order_relaxed); }
inline const char* Status() { return g_status.load(std::memory_order_relaxed); }
inline int TargetCount() { return g_targetCount.load(std::memory_order_relaxed); }
inline float CurrentYaw() { return g_currentYaw.load(std::memory_order_relaxed); }

inline void Tick() {
    if (runtime_diagnostics::Bypassed()) return;

    const auto o = runtime_offsets::Current();
    if (!o || !o->client ||
        o->client != reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll"))) {
        g_status = "Rage: waiting for schema";
        return;
    }
    const uintptr_t local = LocalPawn(*o);
    if (!lp_valid(local)) {}

    g_status = "Rage: running";
}

inline void Release() {
    const auto o = runtime_offsets::Current();
    if (o && o->client) SetAttack(*o, false);
    g_pendingShot = {};
}

} // namespace rage
'@

# the placeholder above is replaced below with the real Tick body
$rageBot = $rageBot.Replace(@'
inline void Tick() {
    if (runtime_diagnostics::Bypassed()) return;

    const auto o = runtime_offsets::Current();
    if (!o || !o->client ||
        o->client != reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll"))) {
        g_status = "Rage: waiting for schema";
        return;
    }
    const uintptr_t local = LocalPawn(*o);
    if (!lp_valid(local)) {}

    g_status = "Rage: running";
}
'@, @'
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

    Collect(*o, local, int(localTeam), eye, settings.fov, settings.maxDistance);

    // Mode 1 latches on `enabled`, so the caller flips it on a key press.
    const bool held = g_holding.load(std::memory_order_relaxed);
    const bool active = settings.enabled && (settings.mode == 1 || held);
    if (!active) {
        g_status = settings.enabled ? "Rage: armed" : "Rage: off";
        if (settings.autofire) SetAttack(*o, false);
        return;
    }

    if (settings.autoscope && !Scoped(*o, local)) SetScoped(*o, true);

    Solution best{};
    if (!Solve(*o, eye, WeaponDamage(ActiveWeaponIndex(*o, local)), best)) {
        g_status = "Rage: no valid target";
        if (settings.autofire) SetAttack(*o, false);
        ApplyAntiAim(*o, eye);
        return;
    }

    if (settings.aaActiveWhenFiring) ApplyAntiAim(*o, eye);
    AimAt(*o, eye, best.point);
    g_status = best.wallbang ? "Rage: firing (wallbang)" : "Rage: firing";

    if (!settings.autofire) return;
    if (settings.autostop && !OnGround(*o, local)) return;

    g_pendingShot = ShotRecord{best.enemy->pawn, best.enemy->index,
                               best.enemy->health, GetTickCount64()};
    SetAttack(*o, true);
}
'@)

$rageMenu = @'
#pragma once
#include "src/rage/RageBot.hpp"
#include "src/menu/ArcticUiControls.hpp"
#include <cstdio>
#include <functional>
#include <string>

namespace rage {
namespace {

struct TabApi {
    float scale = 1.f;
    std::function<bool(const char*, const char*, int, int, int)> beginCard;
    std::function<void()> endCard;
    std::function<bool(const char*, const char*, bool&, void*, bool, bool, const char*, bool)> check;
    std::function<void(const char*)> reveal;
};

inline void FloatRow(const char* id, const char* label, float& value,
                     float low, float high, const char* format) {
    char text[32];
    std::snprintf(text, sizeof(text), format, value);
    arctic_ui::ScalarRow(id, id, label, text, value, low, high,
                         arctic_controls::scale,
                         ImGui::GetColorU32(ImGuiCol_Text));
}

inline bool KeyCapture(int& key) {
    for (int candidate = ImGuiKey_NamedKey_BEGIN; candidate <= ImGuiKey_MouseX2; ++candidate) {
        if (candidate >= ImGuiKey_GamepadStart && candidate < ImGuiKey_MouseLeft) continue;
        if (!ImGui::IsKeyPressed(static_cast<ImGuiKey>(candidate), false)) continue;
        key = candidate;
        return true;
    }
    return false;
}

} // namespace

inline void RenderTab(const TabApi& api) {
    if (api.beginCard("##rageTargeting", "Targeting", 0, 0, 1)) {
        api.check("rageEnabled", "Enable Ragebot", settings.enabled, nullptr, true, true, nullptr, false);
        api.reveal("Enable Ragebot");

        ImGui::TextUnformatted("Rage key");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1);
        const std::string keyLabel = "Bind: " + std::string(ImGui::GetKeyName((ImGuiKey)settings.key));
        if (ImGui::Button(keyLabel.c_str(), ImVec2(-1, arctic_ui::DropdownHeight())))
            ImGui::OpenPopup("##rageKeyPopup");
        if (ImGui::BeginPopup("##rageKeyPopup")) {
            if (KeyCapture(settings.key)) ImGui::CloseCurrentPopup();
            ImGui::TextDisabled("Press a key. Esc cancels.");
            if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }

        const char* modes[] = {"On hold", "Toggle"};
        ImGui::SetNextItemWidth(-1);
        ImGui::Combo("##rageMode", &settings.mode, modes, IM_ARRAYSIZE(modes));

        FloatRow("##rageFov", "FOV", settings.fov, 1.f, 360.f, "%.0f deg");
        api.reveal("FOV");
        FloatRow("##rageRange", "Max distance", settings.maxDistance, 5.f, 400.f, "%.0f m");
        api.reveal("Max distance");

        ImGui::SeparatorText("Hitboxes");
        struct BoxRow { const char* label; std::uint32_t bit; };
        static constexpr BoxRow boxes[] = {
            {"Head", HitboxHead}, {"Neck", HitboxNeck}, {"Chest", HitboxChest},
            {"Stomach", HitboxStomach}, {"Pelvis", HitboxPelvis}};
        for (const auto& row : boxes) {
            bool on = (settings.hitboxes & row.bit) != 0;
            if (ImGui::Checkbox(row.label, &on))
                settings.hitboxes = on ? (settings.hitboxes | row.bit)
                                       : (settings.hitboxes & ~row.bit);
        }
        if (settings.hitboxes == 0) settings.hitboxes = HitboxHead;

        api.check("ragePreferHead", "Prefer head", settings.preferHead, nullptr, true, true, nullptr, false);
        ImGui::SetNextItemWidth(-1);
        ImGui::SliderInt("##rageMulti", &settings.multipoint, 1, 5, "Multi-point %d");
        FloatRow("##rageMultiScale", "Point spread", settings.multipointScale, .1f, 1.f, "%.2f");
        FloatRow("##rageMinDamage", "Min damage", settings.minDamage, 1.f, 150.f, "%.0f");
        api.reveal("Min damage");
        FloatRow("##rageMinHitchance", "Min hitchance", settings.minHitchance, 0.f, 100.f, "%.0f%%");
        api.reveal("Min hitchance");
        api.endCard();
    }

    if (api.beginCard("##rageShooting", "Shooting", 1, 0, 1)) {
        api.check("rageAutofire", "Auto fire", settings.autofire, nullptr, true, true, nullptr, false);
        api.check("rageAutoscope", "Auto scope", settings.autoscope, nullptr, true, true, nullptr, false);
        api.check("rageAutostop", "Auto stop", settings.autostop, nullptr, true, true, nullptr, false);
        FloatRow("##rageShotDelay", "Shot delay", settings.shotDelayMs, 0.f, 500.f, "%.0f ms");
        FloatRow("##rageSpread", "Spread cone", settings.spreadDeg, 0.f, 5.f, "%.2f deg");
        api.reveal("Spread cone");
        api.check("rageWallbang", "Wallbang", settings.wallbang, nullptr, true, true, nullptr, false);
        ImGui::BeginDisabled(!settings.wallbang);
        FloatRow("##rageWallScale", "Wall damage", settings.wallbangScale, .1f, 1.f, "%.2f");
        ImGui::EndDisabled();
        ImGui::Separator();
        ImGui::TextDisabled("%s", Status());
        ImGui::TextDisabled("%d targets  |  yaw %.0f", TargetCount(), CurrentYaw());
        api.endCard();
    }

    if (api.beginCard("##rageResolver", "Resolver", 1, 1, 2)) {
        api.check("rageResolver", "Enable resolver", settings.resolver, nullptr, true, true, nullptr, false);
        ImGui::BeginDisabled(!settings.resolver);
        const char* resolverModes[] = {"Estimate", "Brute force", "Hybrid"};
        ImGui::SetNextItemWidth(-1);
        ImGui::Combo("##rageResolverMode", &settings.resolverMode, resolverModes, IM_ARRAYSIZE(resolverModes));
        ImGui::TextWrapped("Estimate compares the shoulder-bone yaw against the networked eye "
                           "angles. Hybrid rotates the brute set after two confirmed misses.");
        api.check("rageBacktrack", "Backtrack", settings.backtrack, nullptr, true, true, nullptr, false);
        ImGui::BeginDisabled(!settings.backtrack);
        FloatRow("##rageBacktrackMs", "Window", settings.backtrackMs, 0.f, 200.f, "%.0f ms");
        ImGui::EndDisabled();
        ImGui::EndDisabled();
        api.endCard();
    }

    if (api.beginCard("##rageAntiAim", "Anti-aim", 0, 1, 2)) {
        api.check("rageAntiAim", "Enable anti-aim", settings.antiAim, nullptr, true, true, nullptr, false);
        ImGui::BeginDisabled(!settings.antiAim);
        const char* bases[] = {"Local view", "Back", "At targets", "Left", "Right", "Jitter"};
        ImGui::SetNextItemWidth(-1);
        ImGui::Combo("##rageYawBase", &settings.yawBase, bases, IM_ARRAYSIZE(bases));
        const char* pitches[] = {"None", "Down", "Up", "Zero", "Fake"};
        ImGui::SetNextItemWidth(-1);
        ImGui::Combo("##ragePitch", &settings.pitchMode, pitches, IM_ARRAYSIZE(pitches));
        FloatRow("##ragePitchValue", "Pitch", settings.pitchValue, -89.f, 89.f, "%.0f deg");
        FloatRow("##rageYawOffset", "Yaw offset", settings.yawOffset, -180.f, 180.f, "%.0f deg");
        FloatRow("##rageJitter", "Jitter", settings.jitterRange, 0.f, 180.f, "%.0f deg");
        FloatRow("##rageDesync", "Desync limit", settings.desyncLimit, 0.f, 58.f, "%.0f deg");
        api.check("rageAaFiring", "Active while firing", settings.aaActiveWhenFiring,
                  nullptr, true, true, nullptr, false);
        ImGui::EndDisabled();
        api.endCard();
    }
}

} // namespace rage
'@

if ($DryRun) {
    Write-Host "  would write src\rage\RageSettings.hpp ($($rageSettings.Length) chars)"
    Write-Host "  would write src\rage\RageBot.hpp      ($($rageBot.Length) chars)"
    Write-Host "  would write src\rage\RageMenu.hpp     ($($rageMenu.Length) chars)"
} else {
    Save-Text 'src/rage/RageSettings.hpp' $rageSettings
    Save-Text 'src/rage/RageBot.hpp'      $rageBot
    Save-Text 'src/rage/RageMenu.hpp'     $rageMenu
    Write-Host "  wrote src\rage\RageSettings.hpp"
    Write-Host "  wrote src\rage\RageBot.hpp"
    Write-Host "  wrote src\rage\RageMenu.hpp"
}

# ---------------------------------------------------------------------------
# 2. patches
# ---------------------------------------------------------------------------
Write-Host "`n=== patching existing files ==="
$results = New-Object System.Collections.Generic.List[object]

# --- Settings.cpp ---------------------------------------------------------
$results.Add((Set-Patch 'settings-include' 'src/settings/Settings.cpp' `
    '#include "Settings\.hpp"' `
    "#include `"Settings.hpp`"`r`n#include `"src/rage/RageSettings.hpp`""))

$results.Add((Set-Patch 'settings-visit' 'src/settings/Settings.cpp' `
    'visit\("miscCameraFov", miscCameraFov\);' `
    "visit(`"miscCameraFov`", miscCameraFov);`r`n    rage::Visit(rage::settings, visit);"))

$results.Add((Set-Patch 'settings-defaults' 'src/settings/Settings.cpp' `
    'if \(!values\.contains\("miscCameraFov"\)\)\s*\r?\n\s*values\["miscCameraFov"\] = 90\.f;' `
    ([scriptblock]{
        param($m)
        $text = $m.Value
        $nl = if ($text -match "`r`n") { "`r`n" } else { "`n" }
        $text + $nl + $nl + "        {" + $nl +
        "            rage::Settings rageDefaults;" + $nl +
        "            rage::Visit(rageDefaults, [&](const char* key, const auto& value) {" + $nl +
        "                if (!values.contains(key)) values[key] = value;" + $nl +
        "            });" + $nl +
        "        }"
    })))

$results.Add((Set-Patch 'settings-bounds' 'src/settings/Settings.cpp' `
    '\} else if \(key == "miscHitSoundVolume"\)' `
    "} else if (rage::Bounds(key, low, high)) {`r`n                    // handled by rage::Bounds`r`n                } else if (key == `"miscHitSoundVolume`")"))

# --- Base_Menu.cpp -------------------------------------------------------
$results.Add((Set-Patch 'render-include' 'src/menu/Base_Menu.cpp' `
    '#include "src/menu/Menu_State\.hpp"' `
    "#include `"src/menu/Menu_State.hpp`"`r`n#include `"src/rage/RageMenu.hpp`""))

$results.Add((Set-Patch 'render-descriptions' 'src/menu/Base_Menu.cpp' `
    '"Live players and individual preferences\."' `
    '"Live players and individual preferences.", "Aggressive targeting, resolver and anti-aim."'))

$results.Add((Set-Patch 'render-pages-env' 'src/menu/Base_Menu.cpp' `
    'const char\* pages\[\] = \{"aimbot", "esp", "skins", "misc", "settings", "world", "players"\};' `
    'const char* pages[] = {"aimbot", "esp", "skins", "misc", "settings", "world", "players", "rage"};'))

$results.Add((Set-Patch 'render-pages-loop' 'src/menu/Base_Menu.cpp' `
    'for \(int i = 0; i < 7; \+\+i\)(\s*)if \(\*page == pages\[i\]\)' `
    ([scriptblock]{ param($m) "for (int i = 0; i < 8; ++i)$($m.Groups[1].Value)if (*page == pages[i])" })))

$results.Add((Set-Patch 'render-dock-pages' 'src/menu/Base_Menu.cpp' `
    'constexpr int pages\[\] = \{0, 1, 2, 3, 6, 4\};' `
    'constexpr int pages[] = {0, 1, 2, 3, 6, 7, 4};'))

$results.Add((Set-Patch 'render-dock-glyphs' 'src/menu/Base_Menu.cpp' `
    'constexpr int glyphs\[\] = \{0, 1, 2, 3, 6, 4\};' `
    'constexpr int glyphs[] = {0, 1, 2, 3, 6, 8, 4};'))

$results.Add((Set-Patch 'render-dock-names' 'src/menu/Base_Menu.cpp' `
    '"Misc", "Player List", "Settings"\};' `
    '"Misc", "Player List", "Rage", "Settings"};'))

$results.Add((Set-Patch 'render-dock-loop' 'src/menu/Base_Menu.cpp' `
    'for \(int i = 0; i < 6; \+\+i\) \{(\s*)ImGui::PushID\(i\);' `
    ([scriptblock]{ param($m) "for (int i = 0; i < 7; ++i) {$($m.Groups[1].Value)ImGui::PushID(i);" })))

$results.Add((Set-Patch 'render-dock-pitch' 'src/menu/Base_Menu.cpp' `
    'constexpr float tile = 52\.f, pitch = 62\.f;' `
    'constexpr float tile = 52.f, pitch = 56.f;'))

$results.Add((Set-Patch 'render-dock-y' 'src/menu/Base_Menu.cpp' `
    'const float y = \(230\.f \+ 620\.f - 5\.f \* pitch - tile\) \* \.5f \+ i \* pitch;' `
    'const float y = (230.f + 620.f - 6.f * pitch - tile) * .5f + i * pitch;'))

$results.Add((Set-Patch 'render-dock-icon' 'src/menu/Base_Menu.cpp' `
    '\} else \{\s*\r?\n\s*line\(-10, -7, 10, -7\);' `
    ([scriptblock]{
        param($m)
        $text = $m.Value
        $nl = if ($text -match "`r`n") { "`r`n" } else { "`n" }
        "} else if (index == 8) {" + $nl +
        "                // Rage: bolt" + $nl +
        "                draw->AddTriangleFilled(q(2, -11), q(9, -1), q(-2, -1), colour);" + $nl +
        "                draw->AddTriangleFilled(q(-2, 11), q(-9, 1), q(2, 1), colour);" + $nl +
        "            } else {" + $nl +
        "                line(-10, -7, 10, -7);"
    })))

$results.Add((Set-Patch 'render-panels' 'src/menu/Base_Menu.cpp' `
    'else if \(activeTab == 6\) defaults = \{\{\{"##livePlayerRoster"\}, \{"##livePlayerControls"\}\}\};' `
    "else if (activeTab == 6) defaults = {{{`"##livePlayerRoster`"}, {`"##livePlayerControls`"}}};`r`n        else if (activeTab == 7) defaults = {{{`"##rageTargeting`", `"##rageAntiAim`"}, {`"##rageShooting`", `"##rageResolver`"}}};"))

$results.Add((Set-Patch 'render-body' 'src/menu/Base_Menu.cpp' `
    '\}\s*else\s*\{(\s*\r?\n\s*)arctic_settings::Render\(' `
    ([scriptblock]{
        param($m)
        $lead = $m.Groups[1].Value
        $nl = if ($lead -match "`r`n") { "`r`n" } else { "`n" }
        $indent = ($lead -split "`n")[-1]
        $branch = @(
            "} else if (activeTab == 7) {"
            "            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,"
            "                ImVec2(8 * scale, 8 * scale * appearance::Density()));"
            "            rage::RenderTab({scale,"
            "                [&](const char* id, const char* title, int column, int row, int rows) {"
            "                    return beginCard(id, title, column, row, rows);"
            "                },"
            "                endCard,"
            "                [&](const char* id, const char* label, bool& value, void* colour,"
            "                    bool always, bool markDirty, const char* display, bool expandable) {"
            "                    return check(id, label, value, static_cast<ImVec4*>(colour), always,"
            "                                 markDirty, display, expandable);"
            "                },"
            "                reveal});"
            "            ImGui::PopStyleVar();"
            "        } else {"
        ) -join $nl
        $branch + $lead + "arctic_settings::Render("
    })))

$results.Add((Set-Patch 'render-search' 'src/menu/Base_Menu.cpp' `
    '\{3, "Match utilities", "Prevent AFK Kick", "anti afk"\},' `
    ([scriptblock]{
        param($m)
        $nl = if ($m.Value -match "`r`n") { "`r`n" } else { "`n" }
        $m.Value + $nl + (@(
            '        {7, "Targeting", "Enable Ragebot", "rage ragebot automatic shooting"},'
            '        {7, "Targeting", "Min damage", "rage damage threshold"},'
            '        {7, "Targeting", "Min hitchance", "rage accuracy percentage"},'
            '        {7, "Shooting", "Wallbang", "penetration through walls"},'
            '        {7, "Shooting", "Auto fire", "automatic shooting"},'
            '        {7, "Shooting", "Auto scope", "scope sniper zoom"},'
            '        {7, "Resolver", "Enable resolver", "desync anti-aim break"},'
            '        {7, "Resolver", "Backtrack", "lag compensation history"},'
            '        {7, "Anti-aim", "Enable anti-aim", "antiaim aa desync jitter yaw"},'
            '        {7, "Anti-aim", "Yaw base", "antiaim jitter direction"},'
        ) -join $nl)
    })))

# --- Menu_State.hpp: tabs[] grows to 8 -----------------------------------
$stateText = Get-Text 'src/menu/Menu_State.hpp'
if ($null -eq $stateText) {
    $results.Add((New-Result 'state-tabs' 'SKIP' 'missing src/menu/Menu_State.hpp'))
} elseif ($stateText -match '"Rage"') {
    $results.Add((New-Result 'state-tabs' 'SKIP' 'already present'))
} else {
    $rx = [regex]::new('(tabs\s*\[\s*\]\s*=\s*\{)([^}]*)(\})', 'Singleline')
    $m = $rx.Match($stateText)
    if (-not $m.Success) {
        $results.Add((New-Result 'state-tabs' 'SKIP' 'tabs[] not found'))
    } else {
        $updated = $rx.Replace($stateText, { param($x) $x.Groups[1].Value + $x.Groups[2].Value.TrimEnd() + ', "Rage"' + $x.Groups[3].Value }, 1)
        if (-not $DryRun) { Save-Text 'src/menu/Menu_State.hpp' $updated }
        $results.Add((New-Result 'state-tabs' 'OK' 'appended "Rage"'))
    }
}

# ---------------------------------------------------------------------------
# 3. report
# ---------------------------------------------------------------------------
Write-Host "`n=== report ==="
$results | Format-Table -AutoSize Patch, Status, Detail | Out-String | Write-Host

$skipped = @($results | Where-Object { $_.Status -ne 'OK' })
if ($skipped.Count -gt 0) {
    Write-Host "`nManual steps for the skipped patches:" -ForegroundColor Yellow
    foreach ($item in $skipped) {
        Write-Host ("  {0}: {1}" -f $item.Patch, $item.Detail)
    }
    Write-Host @"

  Sidebar (required, or sidebar.category(7) reads out of bounds):
    run  .\Install-Rage.ps1 -Report  and look for 'category(' to find the
    table, then add a 7th entry with sections Targeting / Shooting /
    Resolver / Anti-aim.

  Rage is tab index 7 and must stay LAST so no activeTab literal shifts
  (5 = World, 6 = Player List).
"@
}

if (-not $DryRun) {
    Write-Host "`nNext, at the runtime tick where camera_runtime::SetOptions lives:" -ForegroundColor Green
    Write-Host @"
    rage::SetEnabled(rage::settings.enabled);
    rage::SetHolding(ImGui::IsKeyDown((ImGuiKey)rage::settings.key));
    if (rage::settings.enabled) rage::Tick(); else rage::Release();
"@
    Write-Host "`nBackups are next to each edited file as *.bak"
}
