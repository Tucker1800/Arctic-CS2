<#
  Arctic-CS2 grenade trajectory fix. Idempotent.
  Applies: map-mesh collision provider, auto game-dir detection, gravity override,
           throw-speed fix, wider phys scan bounds, call-site retarget.
  Usage:  powershell -ExecutionPolicy Bypass -File .\Apply-GrenadeFix.ps1 [-DryRun] [-SkipCallSite]
#>
param(
    [switch]$DryRun,
    [switch]$SkipCallSite
)
$ErrorActionPreference = 'Stop'
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'

$Root = (Get-Location).Path
if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'src'))) { $Root = $PSScriptRoot }
Write-Host "Repo root: $Root" -ForegroundColor White
if (-not (Test-Path (Join-Path $Root 'src'))) {
    Write-Host "[!!] 'src' not found - run this from the Arctic-CS2 repo root" -ForegroundColor Red
    exit 1
}

# ---------- helpers ----------
$script:FileCache = @{}
$script:BomMap = @{}

function Step([string]$m) { Write-Host "== $m" -ForegroundColor Cyan }
function Note([string]$m) { Write-Host "   $m" -ForegroundColor DarkGray }
function Good([string]$m) { Write-Host "   [OK] $m" -ForegroundColor Green }
function Warn([string]$m) { Write-Host "   [!!] $m" -ForegroundColor Yellow }

function Resolve-Source([string]$name) {
    if ($script:FileCache.ContainsKey($name)) { return $script:FileCache[$name] }
    $hit = Get-ChildItem -Path $Root -Recurse -File -Filter $name -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -notmatch '\\(x64|\.git|third_party|build|out)\\' } |
        Sort-Object FullName | Select-Object -First 1
    if (-not $hit) { return $null }
    $script:FileCache[$name] = $hit.FullName
    return $hit.FullName
}
function Had-Bom([string]$p) {
    $fs = [System.IO.File]::OpenRead($p)
    try {
        $b = New-Object byte[] 3
        $n = $fs.Read($b, 0, 3)
        if ($n -eq 3 -and $b[0] -eq 0xEF -and $b[1] -eq 0xBB -and $b[2] -eq 0xBF) { return $true }
        return $false
    } finally { $fs.Close() }
}
function Get-Lines([string]$p) {
    if (-not $script:BomMap.ContainsKey($p)) { $script:BomMap[$p] = (Had-Bom $p) }
    return ,([System.IO.File]::ReadAllLines($p))
}
function Save-Lines([string]$p, [string[]]$lines) {
    if (-not $script:BomMap.ContainsKey($p)) { $script:BomMap[$p] = (Had-Bom $p) }
    $enc = New-Object System.Text.UTF8Encoding($script:BomMap[$p])
    [System.IO.File]::WriteAllLines($p, $lines, $enc)
}
function Backup([string]$p) {
    $b = "$p.$stamp.bak"
    Copy-Item -LiteralPath $p -Destination $b -Force
    Good ("backup -> " + (Split-Path -Leaf $b))
}
function Insert-AfterIndex([string[]]$lines, [int]$at, [string[]]$block) {
    $out = New-Object System.Collections.Generic.List[string]
    for ($i = 0; $i -le $at; $i++) { $out.Add($lines[$i]) }
    foreach ($b in $block) { $out.Add($b) }
    for ($i = $at + 1; $i -lt $lines.Count; $i++) { $out.Add($lines[$i]) }
    return ,$out.ToArray()
}
function Insert-BeforeIndex([string[]]$lines, [int]$at, [string[]]$block) {
    $out = New-Object System.Collections.Generic.List[string]
    for ($i = 0; $i -lt $at; $i++) { $out.Add($lines[$i]) }
    foreach ($b in $block) { $out.Add($b) }
    for ($i = $at; $i -lt $lines.Count; $i++) { $out.Add($lines[$i]) }
    return ,$out.ToArray()
}
function Find-Line([string[]]$lines, [string]$pattern, [int]$from = 0) {
    for ($i = $from; $i -lt $lines.Count; $i++) { if ($lines[$i] -match $pattern) { return $i } }
    return -1
}
function Find-LastNamespaceClose([string[]]$lines) {
    for ($i = $lines.Count - 1; $i -ge 0; $i--) {
        if ($lines[$i] -match '^\}\s*//\s*namespace') { return $i }
    }
    return -1
}

# ---------- resolve ----------
$predH = Resolve-Source 'grenade_prediction.h'
$predC = Resolve-Source 'grenade_prediction.cpp'
$meshH = Resolve-Source 'grenade_collision_mesh.h'
$meshC = Resolve-Source 'grenade_collision_mesh.cpp'
$mapH  = Resolve-Source 'MapPhysics.hpp'
$mapC  = Resolve-Source 'MapPhysics.cpp'

$missing = @()
foreach ($pair in @(@('grenade_prediction.h',$predH),@('grenade_prediction.cpp',$predC),
                    @('grenade_collision_mesh.h',$meshH),@('grenade_collision_mesh.cpp',$meshC),
                    @('MapPhysics.hpp',$mapH),@('MapPhysics.cpp',$mapC))) {
    if (-not $pair[1]) { $missing += $pair[0] }
}
if ($missing.Count -gt 0) {
    Write-Host ("[!!] not found: " + ($missing -join ', ')) -ForegroundColor Red
    exit 1
}
Good 'all six source files located'

if (-not $DryRun) {
    Step 'Backups'
    foreach ($f in @($predH,$predC,$meshH,$meshC,$mapH,$mapC)) { Backup $f }
}

# ---------- 1. grenade_prediction.h ----------
Step 'grenade_prediction.h - gravity override declarations'
$lines = Get-Lines $predH
if ((Find-Line $lines 'SetSimGravity') -ge 0) {
    Note 'already present, skipped'
} else {
    $at = Find-Line $lines 'constexpr\s+float\s+kGravity'
    if ($at -lt 0) { Warn 'kGravity line not found, skipped' }
    else {
        $block = @(
            '',
            '// ARCTIC-GRENADE-FIX: simulation gravity (sv_gravity * grenade scale).',
            'void SetSimGravity(float unitsPerSecondSquared);',
            'float SimGravity();'
        )
        $lines = Insert-AfterIndex $lines $at $block
        if (-not $DryRun) { Save-Lines $predH $lines }
        Good 'declarations inserted'
    }
}

# ---------- 2. grenade_prediction.cpp (full replacement) ----------
Step 'grenade_prediction.cpp - full rewrite'
$lines = Get-Lines $predC
if ($lines.Count -gt 0 -and $lines[0] -match 'ARCTIC-GRENADE-FIX') {
    Note 'already rewritten, skipped'
} else {
    $PredCpp = @'
// ARCTIC-GRENADE-FIX v1 - do not re-patch, this file is canonical
#include "grenade_prediction.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace arctic::grenades {
namespace {
constexpr float kStopSpeedSq = 2036.0f;
constexpr float kMolotovSlopeZ = 0.8660254f;
constexpr float kSteepNormalZ = 0.7f;
constexpr float kSteepSpeedSq = 96000.0f;
constexpr float kEpsilon = 1.0e-5f;
constexpr int kPointStride = 1;
constexpr int kMaxBounces = 20;
constexpr float kPi = 3.14159265358979323846f;
constexpr float kHeFuse = 1.5f;
constexpr float kFireFuse = 2.0f;

float g_gravity = kGravity; // sv_gravity (800) * grenade scale (0.4)

Vec3 Cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
bool Finite(const Angles& a) {
    return std::isfinite(a.pitch) && std::isfinite(a.yaw) && std::isfinite(a.roll);
}
bool ValidTrace(const TraceResult& t) {
    return std::isfinite(t.fraction) && t.fraction >= 0.0f && t.fraction <= 1.0f && t.end_pos.finite() &&
           t.normal.finite() && (!t.hit || (t.normal.length_sq() > 0.99f && t.normal.length_sq() < 1.01f));
}
TraceResult NormaliseTrace(TraceResult t, Vec3 end) {
    if (!t.hit) { t.fraction = 1.0f; t.end_pos = end; t.normal = {}; }
    return t;
}
bool Molotov(GrenadeKind k) {
    return k == GrenadeKind::Molotov || k == GrenadeKind::Incendiary;
}
bool ShouldDetonate(GrenadeKind kind, int tick, bool resting) {
    const float age = static_cast<float>(tick) * kSimDt;
    switch (kind) {
    case GrenadeKind::HE:
    case GrenadeKind::Flashbang:
        return age >= kHeFuse;
    case GrenadeKind::Smoke:
    case GrenadeKind::Decoy:
        return resting || age >= kHeFuse;
    case GrenadeKind::Molotov:
    case GrenadeKind::Incendiary:
        return age >= kFireFuse;
    }
    return false;
}
void AppendTail(Trajectory& t) {
    if (t.points.empty() || (t.points.back() - t.end_pos).length_sq() > 1.0f)
        t.points.push_back(t.end_pos);
}
} // namespace

void SetSimGravity(float g) {
    if (std::isfinite(g) && g > 0.0f) g_gravity = g;
}
float SimGravity() { return g_gravity; }

std::optional<CameraPose> CameraFromViewProjection(const float* m, Vec3 playerOrigin) {
    if (!m || !playerOrigin.finite()) return std::nullopt;
    for (int i = 0; i < 16; ++i) if (!std::isfinite(m[i])) return std::nullopt;
    const Vec3 a{m[0], m[1], m[2]}, b{m[4], m[5], m[6]}, c{m[12], m[13], m[14]};
    const Vec3 bc = Cross(b, c), ca = Cross(c, a), ab = Cross(a, b);
    const float determinant = a.dot(bc), length = c.length();
    if (std::abs(determinant) < 1.e-6f || length < 0.1f) return std::nullopt;
    const Vec3 eye = (bc * (-m[3]) + ca * (-m[7]) + ab * (-m[15])) * (1.0f / determinant);
    const Vec3 offset = eye - playerOrigin;
    if (!eye.finite() || offset.x * offset.x + offset.y * offset.y > 32.0f * 32.0f || offset.z < 16 || offset.z > 100)
        return std::nullopt;
    const Vec3 forward = c * (1.0f / length);
    CameraPose pose{eye, forward, {}};
    pose.angles.pitch = std::atan2(-forward.z, std::sqrt(forward.x * forward.x + forward.y * forward.y)) * 180.0f / kPi;
    pose.angles.yaw = std::atan2(forward.y, forward.x) * 180.0f / kPi;
    return pose;
}
std::optional<GrenadeKind> FromDefinitionIndex(uint16_t id) {
    switch (id) {
    case 43: return GrenadeKind::Flashbang;
    case 44: return GrenadeKind::HE;
    case 45: return GrenadeKind::Smoke;
    case 46: return GrenadeKind::Molotov;
    case 47: return GrenadeKind::Decoy;
    case 48: return GrenadeKind::Incendiary;
    default: return std::nullopt;
    }
}
float DefaultThrowSpeed(GrenadeKind kind) { return Molotov(kind) ? 700.0f : 750.0f; }
float PreviewRadius(GrenadeKind kind) {
    switch (kind) {
    case GrenadeKind::HE: return 350.0f;
    case GrenadeKind::Smoke: return 144.0f;
    case GrenadeKind::Molotov: return 180.0f;
    case GrenadeKind::Incendiary: return 150.0f;
    default: return 0.0f;
    }
}
const char* RadiusLabel(GrenadeKind kind) {
    switch (kind) {
    case GrenadeKind::HE: return "approx HE range: 350u (not guaranteed damage)";
    case GrenadeKind::Smoke: return "approx smoke footprint: 144u";
    case GrenadeKind::Molotov: return "approx fire footprint: 180u";
    case GrenadeKind::Incendiary: return "approx fire footprint: 150u";
    default: return "no fixed effect radius";
    }
}
Vec3 ForwardFromAngles(Angles angles) {
    if (!Finite(angles)) return {};
    const float p = angles.pitch * kPi / 180.0f;
    const float y = angles.yaw * kPi / 180.0f;
    return {std::cos(p) * std::cos(y), std::cos(p) * std::sin(y), -std::sin(p)};
}
Vec3 ComputeInitialVelocity(Angles angles, float base_velocity, float strength, Vec3 inherited_player_velocity) {
    if (!Finite(angles) || !std::isfinite(base_velocity) || base_velocity <= 0.0f ||
        !std::isfinite(strength) || !inherited_player_velocity.finite())
        return {};
    strength = std::clamp(strength, 0.0f, 1.0f);
    if (std::abs(strength - 0.5f) < 0.1f) strength = 0.5f;
    angles.pitch = std::remainder(angles.pitch, 360.f);
    if (angles.pitch > 90.f) angles.pitch -= 360.f;
    else if (angles.pitch < -90.f) angles.pitch += 360.f;
    angles.pitch = std::clamp(angles.pitch, -90.f, 90.f);
    angles.pitch -= (90.0f - std::abs(angles.pitch)) * (10.0f / 90.0f);
    const float throw_speed = (strength * 0.7f + 0.3f) * std::clamp(base_velocity, 15.0f, 750.0f);
    return ForwardFromAngles(angles) * throw_speed + inherited_player_velocity * 1.25f;
}
Vec3 ClipVelocity(Vec3 v, Vec3 n, float overbounce) {
    Vec3 out = v - n * (v.dot(n) * overbounce);
    if (std::abs(out.x) < 0.1f) out.x = 0.0f;
    if (std::abs(out.y) < 0.1f) out.y = 0.0f;
    if (std::abs(out.z) < 0.1f) out.z = 0.0f;
    return out;
}
std::optional<ThrowLaunch> PrepareThrow(Vec3 eye, Angles angles, float base_velocity, float strength,
                                        Vec3 player_velocity, const CollisionProvider& collisions) {
    if (!eye.finite() || !Finite(angles) || !std::isfinite(base_velocity) || base_velocity <= 0 ||
        !std::isfinite(strength) || !player_velocity.finite()) return std::nullopt;
    strength = std::clamp(strength, 0.f, 1.f);
    if (std::abs(strength - .5f) < .1f) strength = .5f;
    const Vec3 direction = ComputeInitialVelocity(angles, base_velocity, 1.f, {});
    const float speed = direction.length();
    if (speed <= 0) return std::nullopt;
    const Vec3 forward = direction * (1.f / speed);
    eye.z += strength * 12.f - 12.f;
    const auto clearance = TraceGrenadeHull(eye, eye + forward * 22.f, collisions);
    if (!clearance) return std::nullopt;
    return ThrowLaunch{clearance->end_pos - forward * 6.f,
                       ComputeInitialVelocity(angles, base_velocity, strength, player_velocity)};
}
std::optional<TraceResult> TraceGrenadeHull(Vec3 start, Vec3 end, const CollisionProvider& collisions) {
    if (!start.finite() || !end.finite()) return std::nullopt;
    if (collisions.hull) {
        auto result = collisions.hull(start, end, kHullRadius);
        if (result && ValidTrace(*result)) return NormaliseTrace(*result, end);
        return std::nullopt;
    }
    if (!collisions.ray) return std::nullopt;
    auto center = collisions.ray(start, end);
    if (!center || !ValidTrace(*center)) return std::nullopt;
    TraceResult best = NormaliseTrace(*center, end);
    Vec3 segment = end - start;
    const float seg_length = segment.length();
    if (seg_length <= kEpsilon) return best;
    const Vec3 dir = segment * (1.0f / seg_length);
    const Vec3 helper = std::abs(dir.z) < 0.9f ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
    const Vec3 raw = Cross(dir, helper);
    const float raw_len = raw.length();
    if (raw_len <= kEpsilon) return best;
    const Vec3 p1 = raw * (1.0f / raw_len);
    const Vec3 p2 = Cross(dir, p1);
    const std::array<Vec3, 4> offsets = {p1 * kHullRadius, p1 * -kHullRadius, p2 * kHullRadius, p2 * -kHullRadius};
    for (const Vec3 offset : offsets) {
        auto t = collisions.ray(start + offset, end + offset);
        if (!t || !ValidTrace(*t)) continue;
        if (t->hit && (!best.hit || t->fraction < best.fraction)) best = *t;
    }
    best.end_pos = start + segment * best.fraction;
    return best;
}
Trajectory Simulate(Vec3 start, Vec3 initial_velocity, GrenadeKind kind, const CollisionProvider& collisions) {
    Trajectory t;
    t.end_pos = start;
    if (!start.finite() || !initial_velocity.finite()) return t;
    t.points.reserve(kMaxTicks / kPointStride + 32);
    if (!collisions.ray && !collisions.hull) { t.reason = EndReason::TraceUnavailable; return t; }
    Vec3 pos = start, vel = initial_velocity;
    int bounce_count = 0;
    bool resting = false;
    for (int tick = 0; tick < kMaxTicks; ++tick) {
        t.duration = tick * kSimDt;
        if (tick % kPointStride == 0) t.points.push_back(pos);
        bool impact_detonated = false, hitThisTick = false;
        float remaining = kSimDt;
        int contacts = 0;
        while (!resting && remaining > kEpsilon) {
            if (++contacts > 8) { t.reason = EndReason::BounceLimit; t.end_pos = pos; AppendTail(t); return t; }
            const Vec3 movement = vel * remaining - Vec3{0, 0, 0.5f * g_gravity * remaining * remaining};
            auto trace = TraceGrenadeHull(pos, pos + movement, collisions);
            if (!trace) { t.reason = EndReason::TraceUnavailable; t.end_pos = pos; AppendTail(t); return t; }
            pos = trace->end_pos;
            const float elapsed = remaining * trace->fraction;
            vel.z -= g_gravity * elapsed;
            if (!trace->hit) break;
            hitThisTick = true;
            t.points.push_back(pos);
            const Vec3 n = trace->normal;
            if (Molotov(kind) && n.z >= kMolotovSlopeZ) { impact_detonated = true; vel = {}; break; }
            if (++bounce_count > kMaxBounces) { t.reason = EndReason::BounceLimit; t.end_pos = pos; AppendTail(t); return t; }
            t.bounces.push_back(pos);
            Vec3 next = ClipVelocity(vel, n, 2.0f) * kElasticity;
            if (n.z > kSteepNormalZ) {
                if (next.length_sq() > kSteepSpeedSq) {
                    const float alignment = next.dot(n) / next.length();
                    if (alignment > 0.5f) next = next * (1.5f - alignment);
                }
                if (next.length_sq() < kStopSpeedSq) { next = {}; resting = true; }
            }
            vel = next;
            pos = pos + n * 0.01f;
            remaining -= elapsed;
        }
        t.end_pos = pos;
        if (hitThisTick && (t.points.empty() || (t.points.back() - pos).length_sq() > 0.25f))
            t.points.push_back(pos);
        if (impact_detonated || ShouldDetonate(kind, tick, resting)) {
            t.reason = EndReason::Detonated;
            t.surface_detonation = impact_detonated || resting;
            AppendTail(t);
            return t;
        }
    }
    t.reason = EndReason::TimedOut;
    AppendTail(t);
    return t;
}
} // namespace arctic::grenades
'@
    if (-not $DryRun) { Save-Lines $predC ($PredCpp -split "`r?`n") }
    Good 'rewritten with gravity override + 750 u/s throw speed'
}

# ---------- 3. grenade_collision_mesh.h ----------
Step 'grenade_collision_mesh.h - provider declarations'
$lines = Get-Lines $meshH
$needMesh = ((Find-Line $lines 'MakeMeshProvider') -lt 0)
$needAuto = ((Find-Line $lines 'MakeAutoProvider') -lt 0)
if (-not $needMesh -and -not $needAuto) {
    Note 'already present, skipped'
} else {
    $at = Find-Line $lines 'CollisionProvider\s+MakeLocalFloorProvider\s*\('
    if ($at -lt 0) { Warn 'MakeLocalFloorProvider declaration not found, skipped' }
    else {
        $block = @()
        if ($needMesh -or $needAuto) { $block += '' ; $block += '// ARCTIC-GRENADE-FIX: mesh-backed and auto (map-or-floor) providers.' }
        if ($needMesh) { $block += 'CollisionProvider MakeMeshProvider(std::shared_ptr<const CollisionMesh> mesh);' }
        if ($needAuto) { $block += 'CollisionProvider MakeAutoProvider(float floorHeight, std::string* error = nullptr);' }
        $lines = Insert-AfterIndex $lines $at $block
        if (-not $DryRun) { Save-Lines $meshH $lines }
        Good 'declarations inserted'
    }
}

# ---------- 4. grenade_collision_mesh.cpp ----------
Step 'grenade_collision_mesh.cpp - MakeMeshProvider definition'
$lines = Get-Lines $meshC
if ((Find-Line $lines 'MakeMeshProvider') -ge 0) {
    Note 'already present, skipped'
} else {
    $at = Find-LastNamespaceClose $lines
    if ($at -lt 0) { Warn 'namespace close not found, skipped' }
    else {
        $block = @'
// ARCTIC-GRENADE-FIX-BEGIN (mesh provider)
CollisionProvider MakeMeshProvider(std::shared_ptr<const CollisionMesh> mesh) {
    CollisionProvider provider;
    if (!mesh) return provider;
    provider.hull = [mesh](Vec3 from, Vec3 to, float radius) -> std::optional<TraceResult> {
        return mesh->TraceSphere(from, to, radius);
    };
    provider.ray = [mesh](Vec3 from, Vec3 to) -> std::optional<TraceResult> {
        return mesh->TraceRay(from, to);
    };
    return provider;
}
// ARCTIC-GRENADE-FIX-END
'@ -split "`r?`n"
        $lines = Insert-BeforeIndex $lines $at $block
        if (-not $DryRun) { Save-Lines $meshC $lines }
        Good 'TraceSphere/TraceRay now reachable through CollisionProvider'
    }
}

# ---------- 5. MapPhysics.hpp ----------
Step 'MapPhysics.hpp - include + declarations'
$lines = Get-Lines $mapH
$changed = $false
if ((Find-Line $lines '#include\s+"grenade_prediction\.h"') -lt 0) {
    $at = Find-Line $lines '#include\s+<vector>'
    if ($at -lt 0) { Warn 'include <vector> not found, skipped include' }
    else {
        $lines = Insert-AfterIndex $lines $at @('#include "grenade_prediction.h"')
        $changed = $true
    }
}
if ((Find-Line $lines 'MakeMapProvider') -lt 0) {
    $at = -1
    for ($i = $lines.Count - 1; $i -ge 0; $i--) { if ($lines[$i].Trim() -eq '}') { $at = $i; break } }
    if ($at -lt 0) { Warn 'closing brace not found, skipped declarations' }
    else {
        $block = @(
            '',
            '// ARCTIC-GRENADE-FIX: cached map geometry + auto provider + context helper.',
            'std::shared_ptr<const CollisionMesh> GetMapMesh(const std::string& map, std::string& error);',
            'CollisionProvider MakeMapProvider(const std::string& map, float floorHeight, std::string& error);',
            'CollisionProvider MakeAutoProvider(float floorHeight, std::string* error = nullptr);',
            'bool LocalThrowContext(std::string& map, Vec3& origin);'
        )
        $lines = Insert-BeforeIndex $lines $at $block
        $changed = $true
    }
}
if ($changed) {
    if (-not $DryRun) { Save-Lines $mapH $lines }
    Good 'header updated'
} else {
    Note 'already present, skipped'
}

# ---------- 6. MapPhysics.cpp ----------
Step 'MapPhysics.cpp - includes, auto game dir, bounds, provider block'
$lines = Get-Lines $mapC

# 6a includes
if ((Find-Line $lines '#include\s+<map>') -lt 0) {
    $at = Find-Line $lines '#include\s+<vector>'
    if ($at -lt 0) { Warn 'include <vector> not found' }
    else {
        $lines = Insert-AfterIndex $lines $at @(
            '#include <map>',
            '#include <mutex>',
            '// ARCTIC-GRENADE-FIX: cheat-side context for the map provider.',
            '#ifdef _WIN32',
            '#include "src/game-state/GsiServer.hpp"',
            '#include "src/memory/LocalMemory.hpp"',
            '#include "src/memory/RuntimeOffsets.hpp"',
            '#endif'
        )
        Good 'includes added'
    }
} else { Note 'includes already present' }

# 6b RootDir -> auto detect
if ((Find-Line $lines 'AutoGameDir') -ge 0) {
    Note 'auto game dir already present'
} else {
    $start = Find-Line $lines 'std::wstring\s+RootDir\s*\(\s*\)'
    if ($start -lt 0) { Warn 'RootDir not found' }
    else {
        $end = -1
        for ($i = $start; $i -lt $lines.Count; $i++) { if ($lines[$i].TrimEnd() -eq '}') { $end = $i; break } }
        if ($end -le $start) { Warn 'RootDir body end not found' }
        else {
            $replacement = @'
std::wstring AutoGameDir() {
    wchar_t exe[MAX_PATH]{};
    if (!GetModuleFileNameW(nullptr, exe, MAX_PATH)) return {};
    std::filesystem::path dir = std::filesystem::path(exe).parent_path();
    for (int depth = 0; depth < 7 && !dir.empty(); ++depth) {
        std::error_code ec;
        if (dir.filename() == L"game") {
            const auto csgo = dir / L"csgo";
            if (std::filesystem::is_directory(csgo, ec)) return csgo.wstring();
        }
        if (dir.filename() == L"csgo" && std::filesystem::is_directory(dir / L"maps", ec))
            return dir.wstring();
        const auto parent = dir.parent_path();
        if (parent == dir) break;
        dir = parent;
    }
    return {};
}

std::wstring RootDir() {
    wchar_t buffer[1024]{};
    const DWORD length = GetEnvironmentVariableW(L"ARCTIC_GAME_DIR", buffer, 1024);
    if (length && length < 1024) return buffer;
    const std::wstring detected = AutoGameDir();
    if (!detected.empty()) return detected;
    return L"E:\\SteamLibrary\\steamapps\\common\\Counter-Strike Global Offensive\\game\\csgo";
}
'@ -split "`r?`n"
            $out = New-Object System.Collections.Generic.List[string]
            for ($i = 0; $i -lt $start; $i++) { $out.Add($lines[$i]) }
            foreach ($r in $replacement) { $out.Add($r) }
            for ($i = $end + 1; $i -lt $lines.Count; $i++) { $out.Add($lines[$i]) }
            $lines = $out.ToArray()
            Good 'game directory now auto-detected from the process path'
        }
    }
}

# 6c widen bounds
$bounds = $false
for ($i = 0; $i -lt $lines.Count; $i++) {
    if ($lines[$i] -match 'std::abs\(v\[0\]\)\s*>\s*6000\.0') {
        $lines[$i] = $lines[$i] -replace 'std::abs\(v\[0\]\)\s*>\s*6000\.0', 'std::abs(v[0]) > 16384.0'
        $lines[$i] = $lines[$i] -replace 'std::abs\(v\[1\]\)\s*>\s*6000\.0', 'std::abs(v[1]) > 16384.0'
        $bounds = $true
    }
    if ($lines[$i] -match 'v\[2\]\s*<\s*-600\.0') {
        $lines[$i] = $lines[$i] -replace 'v\[2\]\s*<\s*-600\.0', 'v[2] < -4096.0'
        $lines[$i] = $lines[$i] -replace 'v\[2\]\s*>\s*1400\.0', 'v[2] > 8192.0'
        $bounds = $true
    }
    if ($lines[$i] -match 'std::abs\(v\[0\]\)\s*\+\s*std::abs\(v\[1\]\)\s*\+\s*std::abs\(v\[2\]\)\s*<\s*0\.5') {
        $lines[$i] = $lines[$i] -replace '<\s*0\.5\)', '< 0.1)'
        $bounds = $true
    }
}
if ($bounds) { Good 'phys scanner bounds widened to full map extent' }
else { Note 'bounds already widened or pattern not found' }

# 6d provider block
if ((Find-Line $lines 'LocalThrowContext') -ge 0) {
    Note 'provider block already present'
} else {
    $at = Find-LastNamespaceClose $lines
    if ($at -lt 0) { Warn 'namespace close not found' }
    else {
        $block = @'
// ARCTIC-GRENADE-FIX-BEGIN (map provider)
std::shared_ptr<const CollisionMesh> GetMapMesh(const std::string& map, std::string& error) {
    static std::mutex mutex;
    static std::map<std::string, std::shared_ptr<const CollisionMesh>> cache;
    std::lock_guard<std::mutex> lock(mutex);
    const auto it = cache.find(map);
    if (it != cache.end()) { error.clear(); return it->second; }

    if (SafeMapName(map)) {
        const std::filesystem::path dir("C:/Users/Owner/Documents/Cheating/Arctic-CS2/maps");
        const std::filesystem::path obj = dir / (map + ".obj");
        std::error_code ec;
        if (std::filesystem::is_regular_file(obj, ec)) {
            std::string loadError;
            auto mesh = CollisionMesh::LoadObj(obj, loadError);
            if (mesh && mesh->TriangleCount() > 0) { cache[map] = mesh; error.clear(); return mesh; }
        }
    }

    std::string local;
    auto mesh = BuildMapPhysicsMesh(map, local);
    if (mesh) { cache[map] = mesh; error.clear(); return mesh; }
    error = local;
    return {};
}

CollisionProvider MakeMapProvider(const std::string& map, float floorHeight, std::string& error) {
    auto mesh = GetMapMesh(map, error);
    if (mesh && mesh->TriangleCount() > 0) return MakeMeshProvider(mesh);
    if (error.empty()) error = "map mesh unavailable; using flat floor";
    else error += "; using flat floor";
    return MakeLocalFloorProvider(floorHeight);
}

bool LocalThrowContext(std::string& map, Vec3& origin) {
    map.clear();
    origin = Vec3{};
#ifdef _WIN32
    map = Gsi().Snapshot().map;
    const auto snap = runtime_offsets::Current();
    if (!snap) return false;
    const auto scene = snap->OptionalField("C_BaseEntity::m_pGameSceneNode");
    const auto absOrigin = snap->OptionalField("CGameSceneNode::m_vecAbsOrigin");
    const auto localG = snap->Global("dwLocalPlayerPawn");
    if (!scene || !absOrigin || !localG) return false;
    uintptr_t local = 0, node = 0;
    if (!local_memory::Read(snap->client + localG, &local, sizeof(local)) || !local) return false;
    if (!local_memory::Read(local + scene, &node, sizeof(node)) || !node) return false;
    Vec3 p{};
    if (!local_memory::Read(node + absOrigin, &p, sizeof(p))) return false;
    if (!p.finite()) return false;
    origin = p;
    return true;
#else
    return false;
#endif
}

CollisionProvider MakeAutoProvider(float floorHeight, std::string* error) {
    std::string map, detail;
    Vec3 feet{};
    CollisionProvider provider;
    if (LocalThrowContext(map, feet)) provider = MakeMapProvider(map, feet.z, detail);
    else { detail = "no local player/map; using flat floor"; provider = MakeLocalFloorProvider(floorHeight); }
    if (error) *error = detail;
    return provider;
}
// ARCTIC-GRENADE-FIX-END
'@ -split "`r?`n"
        $lines = Insert-BeforeIndex $lines $at $block
        Good 'map provider, cache and context helper appended'
    }
}

if (-not $DryRun) { Save-Lines $mapC $lines } else { Note 'MapPhysics.cpp would be written' }

# ---------- 7. retarget call sites ----------
if ($SkipCallSite) {
    Step 'Call-site retarget skipped (-SkipCallSite)'
} else {
    Step 'Retargeting MakeLocalFloorProvider(...) call sites -> MakeAutoProvider(...)'
    $swapped = 0
    $touched = @()
    $files = Get-ChildItem -Path (Join-Path $Root 'src') -Recurse -File -Include *.cpp,*.hpp,*.h -ErrorAction SilentlyContinue |
             Where-Object { $_.FullName -notmatch '\\(x64|\.git|third_party|build|out)\\' }
    foreach ($f in $files) {
        $full = $f.FullName
        if ($full -eq $meshC -or $full -eq $meshH -or $full -eq $mapC -or $full -eq $mapH) { continue }
        $fl = Get-Lines $full
        $did = $false
        for ($i = 0; $i -lt $fl.Count; $i++) {
            if ($fl[$i].TrimStart().StartsWith('//')) { continue }
            if ($fl[$i] -match 'MakeLocalFloorProvider\s*\(') {
                $fl[$i] = $fl[$i] -replace 'MakeLocalFloorProvider(\s*\()', 'MakeAutoProvider$1'
                $did = $true
                $swapped++
            }
        }
        if ($did) {
            $touched += $full
            if (-not $DryRun) { Save-Lines $full $fl }
        }
    }
    if ($swapped -eq 0) {
        Warn 'no call site retargeted - provider is built elsewhere or not at all'
        Warn 'run the Find script and paste the hits back'
    } else {
        Good ("$swapped call(s) retargeted in " + ($touched.Count) + " file(s)")
        foreach ($t in $touched) { Note $t }
    }
}

# ---------- summary ----------
Step 'Summary'
$checks = @(
    @('prediction gravity override', $predH, 'SetSimGravity'),
    @('prediction rewritten',       $predC, 'ARCTIC-GRENADE-FIX'),
    @('mesh provider decl',         $meshH, 'MakeMeshProvider'),
    @('mesh provider impl',         $meshC, 'MakeMeshProvider'),
    @('map provider decl',          $mapH,  'MakeMapProvider'),
    @('auto game dir',              $mapC,  'AutoGameDir'),
    @('map provider impl',          $mapC,  'LocalThrowContext')
)
foreach ($c in $checks) {
    $l = Get-Lines $c[1]
    if ((Find-Line $l $c[2]) -ge 0) { Good $c[0] }
    else { Warn ($c[0] + ' MISSING') }
}

Write-Host ''
if ($DryRun) {
    Write-Host 'DRY RUN - nothing written. Re-run without -DryRun to apply.' -ForegroundColor Yellow
} else {
    Write-Host 'Applied. Next:' -ForegroundColor White
    Write-Host '  1) msbuild .\Arctic-CS2.sln /p:Configuration=Release /p:Platform=x64'
    Write-Host '  2) inject, equip a grenade, then check physmesh.txt for the "v6 tris=" line'
    Write-Host '  3) compare against sv_grenade_trajectory 1 to confirm the arc length matches'
}
