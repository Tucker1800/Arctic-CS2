param([switch]$DryRun)
$ErrorActionPreference = 'Stop'
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$root = (Get-Location).Path
if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'src'))) { $root = $PSScriptRoot }
function Emit([string]$t) { Write-Host $t }
function Good([string]$t) { Write-Host ('   [OK] ' + $t) -ForegroundColor Green }
function Note([string]$t) { Write-Host ('   -- ' + $t) -ForegroundColor DarkGray }
function Warn([string]$t) { Write-Host ('   [!!] ' + $t) -ForegroundColor Yellow }

$cache = @{}
function Resolve-One([string]$name) {
  if ($cache.ContainsKey($name)) { return $cache[$name] }
  $h = Get-ChildItem -Path $root -Recurse -File -Filter $name -ErrorAction SilentlyContinue |
       Where-Object { $_.FullName -notmatch '\\x64\\|\\.git\\|\\third_party\\|\.[0-9]{8}-[0-9]{6}\.bak$' } |
       Sort-Object FullName | Select-Object -First 1
  if (-not $h) { return $null }
  $cache[$name] = $h.FullName
  return $h.FullName
}
$bom = @{}
function Get-Lines([string]$p) {
  if (-not $bom.ContainsKey($p)) {
    $fs = [System.IO.File]::OpenRead($p)
    try {
      $b = New-Object byte[] 3
      $n = $fs.Read($b,0,3)
      $bom[$p] = ($n -eq 3 -and $b[0] -eq 0xEF -and $b[1] -eq 0xBB -and $b[2] -eq 0xBF)
    } finally { $fs.Close() }
  }
  return ,([System.IO.File]::ReadAllLines($p))
}
function Put-Lines([string]$p, [string[]]$lines) {
  $enc = New-Object System.Text.UTF8Encoding($bom[$p])
  [System.IO.File]::WriteAllLines($p, $lines, $enc)
}
function Backup([string]$p) {
  $b = $p + '.' + $stamp + '.bak'
  Copy-Item -LiteralPath $p -Destination $b -Force
  Good ('backup ' + (Split-Path -Leaf $b))
}

$mp = Resolve-One 'MapPhysics.cpp'
$mh = Resolve-One 'MapPhysics.hpp'
if (-not $mp) { Warn 'MapPhysics.cpp not found - wrong directory?'; exit 1 }
$grenadeDir = Split-Path -Parent $mp
$engineHeader = Join-Path $grenadeDir 'grenade_engine_trace.hpp'

Emit '== engine trace provider stub'
if (Test-Path -LiteralPath $engineHeader) { Note 'grenade_engine_trace.hpp already exists' }
else {
  $text = @'
#pragma once
// ARCTIC-GRENADE-ENGINE-TRACE: exact collision straight from the engine.
// Header-only so no .vcxproj edit is required.
//
// TO FINISH (two edits, both marked ADAPT below):
//   1) EngineHull(): forward to the same trace helper the aimbot uses for
//      visibility. Requirements:
//        - swept HULL, extents {-r,-r,-r} .. {r,r,r}
//        - mask MASK_SOLID (0x420B); a mask of 0 returns no hits
//        - filter skips ONLY the local pawn
//        - fill end / normal / fraction, return true on hit
//   2) EngineTraceReady(): return true once EngineHull works.
// Until then this provider is inert and the map/floor path is used unchanged.
#include "grenade_prediction.h"

namespace arctic::grenades {

inline bool EngineHull(const Vec3& from, const Vec3& to, float radius,
                       Vec3& end, Vec3& normal, float& fraction) {
    (void)from; (void)to; (void)radius; (void)end; (void)normal; (void)fraction;
    // ADAPT (1/2): replace this body, keep the signature.
    return false;
}

inline bool EngineTraceReady() {
    // ADAPT (2/2): return true once EngineHull() is wired, e.g. from a single
    // downward probe trace at spawn: static const bool ready = ...;
    return false;
}

inline CollisionProvider MakeEngineProvider() {
    CollisionProvider p;
    p.hull = [](Vec3 a, Vec3 b, float r) -> std::optional<TraceResult> {
        TraceResult t{};
        t.end_pos = b;
        t.fraction = 1.0f;
        Vec3 e = b, n{};
        float f = 1.0f;
        if (!EngineHull(a, b, r, e, n, f)) return t;
        t.hit = true; t.fraction = f; t.end_pos = e; t.normal = n;
        return t;
    };
    return p;
}
} // namespace arctic::grenades
'@
  if (-not $DryRun) { [System.IO.File]::WriteAllText($engineHeader, $text, (New-Object System.Text.UTF8Encoding($false))) }
  Good ('created ' + $engineHeader)
}

Emit '== MapPhysics.cpp'
if (-not $DryRun) { Backup $mp }
$lines = Get-Lines $mp
$changed = $false

# include
$incAt = -1
for ($i=0; $i -lt $lines.Count; $i++) { if ($lines[$i] -match '#include\s+"src/grenades/grenade_collision_mesh\.h"') { $incAt = $i; break } }
if ($incAt -lt 0) { Warn 'collision mesh include not found' }
elseif ((($lines | Where-Object { $_ -match 'grenade_engine_trace\.hpp' }).Count) -eq 0) {
  $out = New-Object System.Collections.Generic.List[string]
  for ($i=0; $i -le $incAt; $i++) { $out.Add($lines[$i]) }
  $out.Add('#include "grenade_engine_trace.hpp" // ARCTIC-GRENADE-ENGINE-TRACE')
  for ($i=$incAt+1; $i -lt $lines.Count; $i++) { $out.Add($lines[$i]) }
  $lines = $out.ToArray(); $changed = $true; Good 'engine header included'
} else { Note 'engine header include present' }

# kMinMapTriangles
$hasGate = (($lines | Where-Object { $_ -match 'kMinMapTriangles' }).Count) -gt 0
if (-not $hasGate) {
  $gAt = -1
  for ($i=0; $i -lt $lines.Count; $i++) { if ($lines[$i] -match 'std::shared_ptr<const CollisionMesh>\s+GetMapMesh') { $gAt = $i; break } }
  if ($gAt -lt 0) { Warn 'GetMapMesh not found' }
  else {
    $out = New-Object System.Collections.Generic.List[string]
    for ($i=0; $i -lt $gAt; $i++) { $out.Add($lines[$i]) }
    $out.Add('// ARCTIC-GATE: a heuristic mesh below this count is worse than a flat floor.')
    $out.Add('constexpr size_t kMinMapTriangles = 20000;')
    $out.Add('')
    for ($i=$gAt; $i -lt $lines.Count; $i++) { $out.Add($lines[$i]) }
    $lines = $out.ToArray(); $changed = $true; Good 'triangle gate constant added'
  }
} else { Note 'triangle gate constant present' }

# gate the two cache inserts
$gateHits = 0
for ($i=0; $i -lt $lines.Count; $i++) {
  if ($lines[$i] -match 'TriangleCount\(\) > 0.*cache\[map\] = mesh') {
    $indent = ($lines[$i] -replace '^(\s*).*','$1')
    $lines[$i] = $indent + 'if (mesh && mesh->TriangleCount() >= kMinMapTriangles) { cache[map] = mesh; error.clear(); return mesh; }'
    $gateHits++
  }
  elseif ($lines[$i] -match '^\s*if \(mesh\) \{ cache\[map\] = mesh') {
    $indent = ($lines[$i] -replace '^(\s*).*','$1')
    $lines[$i] = $indent + 'if (mesh && mesh->TriangleCount() >= kMinMapTriangles) { cache[map] = mesh; error.clear(); return mesh; }'
    $gateHits++
  }
}
if ($gateHits -gt 0) { $changed = $true; Good ("mesh cache gated in $gateHits place(s)") }
else {
  if ($hasGate) { Note 'cache lines already gated' } else { Warn 'cache insert lines not matched - gate not applied' }
}

# LiveMapName
$hasLive = (($lines | Where-Object { $_ -match 'std::string\s+LiveMapName' }).Count) -gt 0
if (-not $hasLive) {
  $lcAt = -1
  for ($i=0; $i -lt $lines.Count; $i++) { if ($lines[$i] -match 'bool LocalThrowContext\s*\(') { $lcAt = $i; break } }
  if ($lcAt -lt 0) { Warn 'LocalThrowContext not found' }
  else {
    $block = @'
// ARCTIC-MAPNAME: the engine global vars beat a possibly stale GSI payload. The
// cheat is internal, so the live level name is already in-process.
std::string LiveMapName() {
    const auto snap = runtime_offsets::Current();
    if (!snap) return {};
    const auto gv = snap->Global("dwGlobalVars");
    const auto off = snap->OptionalField("CGlobalVarsBase::mapname");
    if (!gv || !off) return {};
    uintptr_t p = 0;
    if (!local_memory::Read(snap->client + gv, &p, sizeof(p)) || !p) return {};
    char buf[260]{};
    if (!local_memory::Read(p + off, buf, sizeof(buf) - 1)) return {};
    std::string s(buf);
    const auto slash = s.find_last_of("/\\");
    if (slash != std::string::npos) s = s.substr(slash + 1);
    return s;
}

'@ -split "`r?`n"
    $out = New-Object System.Collections.Generic.List[string]
    for ($i=0; $i -lt $lcAt; $i++) { $out.Add($lines[$i]) }
    foreach ($b in $block) { $out.Add($b) }
    for ($i=$lcAt; $i -lt $lines.Count; $i++) { $out.Add($lines[$i]) }
    $lines = $out.ToArray(); $changed = $true; Good 'LiveMapName added'
  }
} else { Note 'LiveMapName present' }

# prefer engine map name inside LocalThrowContext
$lcAt = -1
for ($i=0; $i -lt $lines.Count; $i++) { if ($lines[$i] -match 'bool LocalThrowContext\s*\(') { $lcAt = $i; break } }
if ($lcAt -ge 0) {
  $gsiAt = -1
  for ($i=$lcAt; $i -lt [Math]::Min($lines.Count, $lcAt + 30); $i++) { if ($lines[$i] -match 'map\s*=\s*Gsi\(\)\.Snapshot\(\)\.map;') { $gsiAt = $i; break } }
  if ($gsiAt -ge 0) {
    $indent = ($lines[$gsiAt] -replace '^(\s*).*','$1')
    $new = @(
      ($indent + 'const std::string engineMap = LiveMapName();'),
      ($indent + 'map = engineMap.empty() ? Gsi().Snapshot().map : engineMap;'),
      ($indent + 'MeshLog(map.empty() ? std::string("?") : map, std::string("map-src=") + (engineMap.empty() ? "gsi" : "engine"));')
    )
    $out = New-Object System.Collections.Generic.List[string]
    for ($i=0; $i -lt $gsiAt; $i++) { $out.Add($lines[$i]) }
    foreach ($n in $new) { $out.Add($n) }
    for ($i=$gsiAt+1; $i -lt $lines.Count; $i++) { $out.Add($lines[$i]) }
    $lines = $out.ToArray(); $changed = $true; Good 'LocalThrowContext prefers engine map name'
  } elseif (($lines | Where-Object { $_ -match 'engineMap' }).Count -gt 0) { Note 'engine map preference already present' }
  else { Warn 'Gsi map assignment inside LocalThrowContext not found' }
}

# engine-first guard in MakeAutoProvider
$hasGuard = (($lines | Where-Object { $_ -match 'EngineTraceReady\(\)' }).Count) -gt 0
if (-not $hasGuard) {
  $maAt = -1
  for ($i=0; $i -lt $lines.Count; $i++) { if ($lines[$i] -match 'CollisionProvider\s+MakeAutoProvider\s*\(') { $maAt = $i; break } }
  if ($maAt -ge 0) {
    $brace = -1
    for ($i=$maAt; $i -lt [Math]::Min($lines.Count, $maAt + 5); $i++) { if ($lines[$i].Trim() -eq '{') { $brace = $i; break } }
    if ($brace -ge 0) {
      $out = New-Object System.Collections.Generic.List[string]
      for ($i=0; $i -le $brace; $i++) { $out.Add($lines[$i]) }
      $out.Add('    // ARCTIC-ENGINE-FIRST: exact engine collision outranks any map file or floor.')
      $out.Add('    if (EngineTraceReady()) { if (error) *error = "engine trace"; return MakeEngineProvider(); }')
      for ($i=$brace+1; $i -lt $lines.Count; $i++) { $out.Add($lines[$i]) }
      $lines = $out.ToArray(); $changed = $true; Good 'engine-first guard added (inert until EngineHull is wired)'
    } else { Warn 'MakeAutoProvider opening brace not found' }
  } else { Warn 'MakeAutoProvider not found' }
} else { Note 'engine-first guard present' }

if ($changed) { if (-not $DryRun) { Put-Lines $mp $lines } else { Note 'would write MapPhysics.cpp' } }
else { Note 'MapPhysics.cpp unchanged' }

Emit '== MapPhysics.hpp'
if ($mh) {
  $hl = Get-Lines $mh
  if ((($hl | Where-Object { $_ -match 'LiveMapName' }).Count) -eq 0) {
    $dAt = -1
    for ($i=0; $i -lt $hl.Count; $i++) { if ($hl[$i] -match 'LocalThrowContext') { $dAt = $i; break } }
    if ($dAt -ge 0) {
      if (-not $DryRun) { Backup $mh }
      $out = New-Object System.Collections.Generic.List[string]
      for ($i=0; $i -le $dAt; $i++) { $out.Add($hl[$i]) }
      $out.Add('std::string LiveMapName(); // ARCTIC-MAPNAME')
      for ($i=$dAt+1; $i -lt $hl.Count; $i++) { $out.Add($hl[$i]) }
      if (-not $DryRun) { Put-Lines $mh $out.ToArray() }
      Good 'LiveMapName declared'
    } else { Warn 'LocalThrowContext declaration not found in header' }
  } else { Note 'LiveMapName already declared' }
} else { Warn 'MapPhysics.hpp not found' }

Write-Host ''
if ($DryRun) { Write-Host 'DRY RUN - nothing written.' -ForegroundColor Yellow }
else {
  Write-Host 'Applied. Next:' -ForegroundColor White
  Write-Host '  1) build the REAL project found by Grenade-Triage2.ps1 (this may be the first real build)'
  Write-Host '  2) check physmesh.txt for "rejected tris=..." - the gate now refuses garbage meshes'
  Write-Host '  3) finish EngineHull in grenade_engine_trace.hpp, then walls become exact'
}
