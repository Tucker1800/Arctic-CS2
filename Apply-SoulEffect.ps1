param([switch]$DryRun)
$ErrorActionPreference = 'Stop'
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$root = (Get-Location).Path
if ($PSScriptRoot -and (Test-Path (Join-Path $PSScriptRoot 'src'))) { $root = $PSScriptRoot }
function Note([string]$m) { Write-Host "   $m" -ForegroundColor DarkGray }
function Ok([string]$m) { Write-Host "   [OK] $m" -ForegroundColor Green }
function Warn([string]$m) { Write-Host "   [!!] $m" -ForegroundColor Yellow }
function Section([string]$m) { Write-Host "`n== $m" -ForegroundColor Cyan }

function Find-One([string]$name) {
    $h = Get-ChildItem -Path $root -Recurse -File -Filter $name -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -notmatch '\\x64\\|\\.git\\|\\third_party\\|\.[0-9]{8}-[0-9]{6}\.bak$' } |
        Sort-Object FullName | Select-Object -First 1
    if ($h) { return $h.FullName }
    return $null
}
$bom = @{}
function Get-Lines([string]$p) {
    if (-not $bom.ContainsKey($p)) { $bom[$p] = (([System.IO.File]::ReadAllBytes($p))[0..2] -join ',') -eq '239,187,191' }
    return ,([System.IO.File]::ReadAllLines($p))
}
function Put-Lines([string]$p, [string[]]$lines) {
    $enc = New-Object System.Text.UTF8Encoding($bom[$p])
    [System.IO.File]::WriteAllLines($p, $lines, $enc)
}
function Backup([string]$p) { Copy-Item -LiteralPath $p -Destination ($p + '.' + $stamp + '.bak') -Force }
function Idx([string[]]$l, [string]$pat, [int]$from = 0) {
    for ($i = $from; $i -lt $l.Count; $i++) { if ($l[$i] -match $pat) { return $i } }
    return -1
}
function Insert-After([string[]]$l, [int]$at, [string[]]$block) {
    $o = New-Object System.Collections.Generic.List[string]
    for ($i = 0; $i -le $at; $i++) { $o.Add($l[$i]) }
    foreach ($b in $block) { $o.Add($b) }
    for ($i = $at + 1; $i -lt $l.Count; $i++) { $o.Add($l[$i]) }
    return ,$o.ToArray()
}

$esp = Find-One 'EspOverlay.cpp'
$menu = Find-One 'Base_Menu.cpp'
if (-not $esp -or -not $menu) { Warn 'EspOverlay.cpp / Base_Menu.cpp not found - wrong dir?'; exit 1 }

# ---- new files ----
Section 'SoulEffect.hpp / .cpp'
$dir = Join-Path $root 'src\visuals\esp'
if (-not (Test-Path $dir)) { $dir = Split-Path -Parent $esp }
$hpp = Join-Path $dir 'SoulEffect.hpp'
$cpp = Join-Path $dir 'SoulEffect.cpp'
Note "target dir: $dir"
if (-not $DryRun) {
    $hppText = @'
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
    bool dissolve = true;
    bool wisps = true;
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
}
'@
    [System.IO.File]::WriteAllText($hpp, $hppText, (New-Object System.Text.UTF8Encoding($false)))
    Ok "wrote $hpp"
}
Note 'SoulEffect.cpp is written by the block in the message; copy it here if the script only made the header.'
Warn 'This script writes the header only. Paste SoulEffect.cpp from the message, then re-run for the edits below.'

# ---- EspOverlay edits ----
Section 'EspOverlay.cpp'
if (-not $DryRun) { Backup $esp }
$l = Get-Lines $esp
$changed = $false

$bi = Idx $l '^#include\s+"src/visuals/esp/So\s*$'
if ($bi -ge 0) { $l[$bi] = '#include "src/visuals/esp/SoulEffect.hpp"'; $changed = $true; Ok 'fixed broken include' }
elseif ((Idx $l 'SoulEffect\.hpp') -ge 0) { Note 'include already fixed' }
else { Warn 'broken include anchor not found' }

$ph = Idx $l '// once, after interfaces are up'
if ($ph -ge 0) {
    $st = Idx $l '^\s*std::string Status\s*\(\s*\)' $ph
    if ($st -gt $ph) {
        $o = New-Object System.Collections.Generic.List[string]
        for ($i = 0; $i -lt $ph; $i++) { $o.Add($l[$i]) }
        for ($i = $st; $i -lt $l.Count; $i++) { $o.Add($l[$i]) }
        $l = $o.ToArray(); $changed = $true; Ok 'removed placeholder block'
    } else { Warn 'Status() not found after placeholder' }
} else { Note 'placeholder block already gone' }

$hIdx = Idx $l 'void Render\s*\(\s*HWND game\s*\)'
if ((Idx $l 'void UpdateSouls\s*\(') -lt 0 -and $hIdx -ge 0) {
    $block = @(
'    ULONGLONG soulPollAt = 0;',
'    void UpdateSouls(uintptr_t list, uintptr_t local, ULONGLONG now) {',
'        if (!arctic::souls::settings.enabled || !list || !client) return;',
'        if (now < soulPollAt) return;',
'        soulPollAt = now + 16;',
'        for (unsigned i = 1; i <= 64; ++i) {',
'            const uintptr_t controller = resolve(list, i);',
'            if (!controller) continue;',
'            std::uint32_t handle = 0;',
'            if (!read(controller + kPawnHandle, handle) || handle == 0xffffffffu) continue;',
'            const uintptr_t pawn = resolve(list, handle);',
'            if (!pawn || pawn == local) continue;',
'            uintptr_t node = 0; int health = 0; Vec3 pos{};',
'            if (!read(pawn + kScene, node) || !node) continue;',
'            if (!read(pawn + kHealth, health)) continue;',
'            if (!read(node + kOrigin, pos)) continue;',
'            if (!std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z)) continue;',
'            arctic::souls::Observe(pawn, health, { pos.x, pos.y, pos.z }, { 0.0f, 0.0f, 0.0f }, true);',
'        }',
'    }',
''
    )
    $l = Insert-After $l ($hIdx - 1) $block; $changed = $true; Ok 'inserted UpdateSouls helper'
} elseif ((Idx $l 'void UpdateSouls\s*\(') -ge 0) { Note 'helper already present' }

$ri = Idx $l '^\s+RefreshAimWeapon\(\);\s*$'
if ($ri -ge 0 -and (Idx $l 'souls::Init\(\)') -lt 0) {
    $l = Insert-After $l $ri @('        arctic::souls::Init();'); $changed = $true; Ok 'Init call added'
}

$si = Idx $l 'DrawSoundMarkers\(draw, size, now\);'
if ($si -ge 0 -and (Idx $l 'UpdateSouls\(entityList') -lt 0) {
    $block = @(
'        if (arctic::souls::settings.enabled) {',
'            uintptr_t soulLocal = 0;',
'            read(client + kLocalPawn, soulLocal);',
'            UpdateSouls(entityList, soulLocal, now);',
'        }'
    )
    $l = Insert-After $l ($si - 1) $block; $changed = $true; Ok 'scan call added'
}

$di = Idx $l 'DrawLiveAreas\(draw, size, now\);'
if ($di -ge 0 -and (Idx $l 'souls::Render\(') -lt 0) {
    $block = @(
'        if (arctic::souls::settings.enabled)',
'            arctic::souls::Render([&](const aim_core::Vec3& p, float& x, float& y) {',
'                ImVec2 screen{};',
'                if (!project({ p.x, p.y, p.z }, size, screen)) return false;',
'                x = screen.x; y = screen.y;',
'                return true;',
'            });'
    )
    $l = Insert-After $l $di $block; $changed = $true; Ok 'wisp draw added'
}

$dc = Idx $l 'void disconnect\s*\(\s*\)'
if ($dc -ge 0 -and (Idx $l 'souls::Reset\(\)' $dc) -lt 0) {
    $cl = Idx $l 'ClearAreas\(\);' $dc
    if ($cl -ge 0) { $l = Insert-After $l $cl @('        arctic::souls::Reset();'); $changed = $true; Ok 'Reset in disconnect' }
}

$mc = Idx $l 'if \(map != collisionMap\)'
if ($mc -ge 0 -and (Idx $l 'souls::Reset\(\)' $mc) -lt 0) {
    $l = Insert-After $l $mc @('                arctic::souls::Reset();'); $changed = $true; Ok 'Reset on map change'
}

if ($changed) { if (-not $DryRun) { Put-Lines $esp $l } else { Note 'would write EspOverlay.cpp' } } else { Note 'EspOverlay unchanged' }

# ---- Base_Menu edits ----
Section 'Base_Menu.cpp'
if (-not $DryRun) { Backup $menu }
$m = Get-Lines $menu
$mChanged = $false

if ((Idx $m 'SoulEffect\.hpp') -lt 0) {
    $a = Idx $m '#include\s+"src/visuals/esp/BspTrace\.hpp"'
    if ($a -ge 0) { $m = Insert-After $m $a @('#include "src/visuals/esp/SoulEffect.hpp"'); $mChanged = $true; Ok 'include added' }
    else { Warn 'BspTrace include anchor not found' }
} else { Note 'include present' }

$d = Idx $m 'defaults = \{\{\{"##effectsCard"\}, \{"##soundCard"\}\}\};'
if ($d -ge 0) {
    $m[$d] = '                defaults = {{{"##effectsCard", "##soulCard"}, {"##soundCard"}}};'
    $mChanged = $true; Ok 'effects default layout updated'
} elseif ((Idx $m '##soulCard"\}') -ge 0) { Note 'default already includes soulCard' }
else { Warn 'effects default anchor not found' }

$b = Idx $m '!bsp_trace::Ready\(\)'
if ($b -ge 0 -and (Idx $m 'beginCard\("##soulCard"') -lt 0) {
    $e = Idx $m '^\s*endCard\(\);\s*$' $b
    if ($e -gt $b) {
        $block = @(
'                beginCard("##soulCard", "Soul effect", 0, 1, 1);',
'                check("soulEnabled", "Soul effect", arctic::souls::settings.enabled, nullptr, true);',
'                ImGui::BeginDisabled(!arctic::souls::settings.enabled);',
'                check("soulDissolve", "Dissolve corpse", arctic::souls::settings.dissolve, nullptr, true);',
'                check("soulWisps", "Rising wisps", arctic::souls::settings.wisps, nullptr, true);',
'                check("soulOnlyKills", "Only my kills", arctic::souls::settings.onlyMyKills, nullptr, true);',
'                {',
'                    static ImVec4 soulColour = ImVec4(0.62f, 0.78f, 1.00f, 1.0f);',
'                    colourRow("soulColour", "Soul colour", soulColour);',
'                    if (editedColour == &soulColour) drawLiveColourPicker();',
'                    arctic::souls::settings.color[0] = soulColour.x;',
'                    arctic::souls::settings.color[1] = soulColour.y;',
'                    arctic::souls::settings.color[2] = soulColour.z;',
'                }',
'                {',
'                    const int n = arctic::souls::PresetCount();',
'                    const char* names[8]{};',
'                    for (int i = 0; i < n && i < 8; ++i) names[i] = arctic::souls::PresetName(i);',
'                    int preset = arctic::souls::settings.particlePreset;',
'                    const int before = preset;',
'                    select("soulPreset", "Particle", names, n, preset);',
'                    if (preset != before) arctic::souls::SetParticlePreset(preset);',
'                }',
'                ImGui::TextDisabled("%s", arctic::souls::Status());',
'                ImGui::EndDisabled();',
'                endCard();'
        )
        $m = Insert-After $m $e $block; $mChanged = $true; Ok 'soul card inserted'
    } else { Warn 'endCard after bsp_trace block not found' }
} elseif ((Idx $m 'beginCard\("##soulCard"') -ge 0) { Note 'soul card already present' }

if ($mChanged) { if (-not $DryRun) { Put-Lines $menu $m } else { Note 'would write Base_Menu.cpp' } } else { Note 'Base_Menu unchanged' }

# ---- project file ----
Section 'vcxproj'
$proj = Get-ChildItem -Path $root -Recurse -File -Filter *.vcxproj -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -notmatch '\\x64\\' } | Select-Object -First 1
if ($proj) {
    $pl = Get-Lines $proj.FullName
    if ((Idx $pl 'SoulEffect\.cpp') -lt 0) {
        $e = Idx $pl 'EspOverlay\.cpp'
        if ($e -ge 0) {
            $pl = Insert-After $pl $e @('    <ClCompile Include="src\visuals\esp\SoulEffect.cpp" />')
            if (-not $DryRun) { Put-Lines $proj.FullName $pl }
            Ok 'added SoulEffect.cpp to project'
        } else { Warn 'EspOverlay.cpp entry not found in vcxproj' }
    } else { Note 'project already lists SoulEffect.cpp' }
} else { Warn 'no vcxproj found' }

Write-Host ''
if ($DryRun) { Write-Host 'DRY RUN - nothing written.' -ForegroundColor Yellow }
else {
    Write-Host 'Done. Next:' -ForegroundColor White
    Write-Host '  1) msbuild the real solution (from the earlier triage)'
    Write-Host '  2) inject, kill a bot, watch for rising wisps (works with no signatures)'
    Write-Host '  3) for the corpse dissolve, wire SetParticleApi() then flip dissolve on'
}
