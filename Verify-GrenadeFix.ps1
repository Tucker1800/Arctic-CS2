$ErrorActionPreference = 'Stop'
$root = (Get-Location).Path
function P($m,$c='Gray'){ Write-Host $m -ForegroundColor $c }

function Find-First([string]$name) {
    $h = Get-ChildItem -Path $root -Recurse -File -Filter $name -ErrorAction SilentlyContinue |
         Where-Object { $_.FullName -notmatch '\\(x64|\.git|third_party|build|out)\\|\.[0-9]{8}-[0-9]{6}\.bak$' } |
         Sort-Object FullName | Select-Object -First 1
    if ($h) { return $h.FullName }
    return $null
}
function Count-Lines([string]$path, [string]$pat) {
    $n = 0
    foreach ($l in [System.IO.File]::ReadAllLines($path)) { if ($l -match $pat) { $n++ } }
    return $n
}

$expect = @(
    @('grenade_prediction.cpp', 'void SetSimGravity',              1),
    @('grenade_prediction.cpp', 'float SimGravity\s*\(',           1),
    @('grenade_prediction.cpp', 'base_velocity \* 0\.9f',          0),
    @('grenade_prediction.cpp', 'ARCTIC-GRENADE-FIX',              1),
    @('grenade_prediction.h',   'SetSimGravity',                   1),
    @('grenade_collision_mesh.h',   'MakeMeshProvider',            1),
    @('grenade_collision_mesh.h',   'MakeAutoProvider',            1),
    @('grenade_collision_mesh.cpp', 'CollisionProvider MakeMeshProvider', 1),
    @('grenade_collision_mesh.cpp', 'ARCTIC-GRENADE-FIX-BEGIN',    1),
    @('MapPhysics.hpp',  'MakeMapProvider\s*\(',                   1),
    @('MapPhysics.hpp',  'MakeAutoProvider\s*\(',                  1),
    @('MapPhysics.hpp',  'LocalThrowContext',                      1),
    @('MapPhysics.cpp',  'std::wstring AutoGameDir',               1),
    @('MapPhysics.cpp',  'CollisionProvider MakeAutoProvider',     1),
    @('MapPhysics.cpp',  'bool LocalThrowContext',                 1),
    @('MapPhysics.cpp',  'ARCTIC-GRENADE-FIX-BEGIN',               1)
)

$fail = 0
foreach ($e in $expect) {
    $path = Find-First $e[0]
    if (-not $path) { P ("[!!] missing file " + $e[0]) 'Red'; $fail++; continue }
    $n = Count-Lines $path $e[1]
    if ($n -eq $e[2]) { P ("[OK] {0,-24} {1,-45} = {2}" -f $e[0], $e[1], $n) 'Green' }
    else { P ("[!!] {0,-24} {1,-45} = {2} (want {3})" -f $e[0], $e[1], $n, $e[2]) 'Red'; $fail++ }
}

P ''
P '--- MapPhysics.cpp phys bounds (must show 16384 / -4096 / 0.1) ---' 'Cyan'
$mp = Find-First 'MapPhysics.cpp'
if ($mp) {
    foreach ($l in [System.IO.File]::ReadAllLines($mp)) {
        if ($l -match 'v\[0\]\).*v\[1\]\)|v\[2\]\s*<|abs\(v\[2\]\)\s*<') { P ('   ' + $l.Trim()) }
    }
}

P ''
P '--- EspOverlay.cpp retarget + includes ---' 'Cyan'
$eo = Find-First 'EspOverlay.cpp'
if ($eo) {
    $lines = [System.IO.File]::ReadAllLines($eo)
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -match 'MakeAutoProvider|MakeLocalFloorProvider') {
            $from = [Math]::Max(0, $i - 2); $to = [Math]::Min($lines.Count - 1, $i + 2)
            for ($j = $from; $j -le $to; $j++) { P ("   {0,5}| {1}" -f ($j + 1), $lines[$j]) }
        }
    }
    $inc = @()
    foreach ($l in $lines) { if ($l -match '^\s*#include') { $inc += $l.Trim() } }
    P '   includes:' 'DarkGray'
    foreach ($l in $inc) { P ('     ' + $l) 'DarkGray' }
    $hasGeo = $false
    foreach ($l in $inc) { if ($l -match 'MapPhysics\.hpp|grenade_collision_mesh\.h') { $hasGeo = $true } }
    if ($hasGeo) { P '   [OK] trajectory header visible here' 'Green' }
    else { P '   [!!] neither MapPhysics.hpp nor grenade_collision_mesh.h included - add one or MakeAutoProvider is undeclared' 'Red'; $fail++ }
} else { P '[!!] EspOverlay.cpp not found' 'Red'; $fail++ }

P ''
if ($fail -eq 0) { P 'ALL CHECKS PASS - safe to build' 'Green' }
else { P ("$fail problem(s) - fix before msbuild") 'Yellow' }
