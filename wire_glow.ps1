#requires -Version 5.1
<#
.SYNOPSIS
    Locates glow wiring points in a CS2 internal cheat tree and wires the glow feature in.

.DESCRIPTION
    Two phases:
      1. Discovery  - scans for the Present hook, the OMSetRenderTargets hook, the
                      device/swapchain globals, the entity API, the W2S helper and the
                      menu file. Prints a scored report with file:line for each role.
      2. Patch      - (only with -Apply) drops in glow_bridge.hpp/.cpp and inserts the
                      call sites, each wrapped in // <glow:auto> markers.

    Dry run is the default. Nothing is written without -Apply.

.PARAMETER Root
    Cheat source root.

.PARAMETER Apply
    Actually write. Without it the script only reports.

.PARAMETER Force
    Overwrite existing glow_bridge files.

.PARAMETER NoBackup
    Skip .glowbak copies.

.PARAMETER FeatureDir
    Where the bridge files go, relative to Root. Default 'features'.

.EXAMPLE
    .\wire_glow.ps1 -Root C:\dev\cheat

.EXAMPLE
    .\wire_glow.ps1 -Root C:\dev\cheat -Apply
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Root,
    [switch]$Apply,
    [switch]$Force,
    [switch]$NoBackup,
    [string]$FeatureDir = 'features'
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$Root = (Resolve-Path -LiteralPath $Root).Path
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$TagOpen  = '// <glow:auto>'
$TagClose = '// </glow:auto>'

# ------------------------------------------------------------------ scanning

$skipDir = '\\(\.git|build|out|bin|obj|third_party|vendor|deps|external|packages)\\'
$exts    = @('*.cpp','*.hpp','*.h','*.cxx','*.cc')

$files = Get-ChildItem -LiteralPath $Root -Recurse -File -Include $exts |
    Where-Object { $_.FullName -notmatch $skipDir }

if (-not $files) { throw "No C++ sources under $Root" }

$source = @{}
foreach ($f in $files) {
    try { $source[$f.FullName] = [System.IO.File]::ReadAllLines($f.FullName) }
    catch { Write-Warning "unreadable: $($f.FullName)" }
}

# role -> ordered patterns, first match wins per file, higher weight = stronger signal
$roles = [ordered]@{
    PresentHook = @(
        @{ p = 'HRESULT\s+(?:__stdcall\s+)?\w*[Pp]resent\w*\s*\(\s*(?:IDXGISwapChain\s*\*|IDXGISwapChain\b)'; w = 100 }
        @{ p = '\b(?:hk|detour|hook|o|orig|original|p)[Pp]resent\w*\s*=\s*(?:reinterpret_cast|[A-Za-z_])';          w = 85  }
        @{ p = 'IDXGISwapChain::Present';                                                                          w = 70  }
        @{ p = '\bSwapChain\w*\s*->\s*Present\s*\(';                                                               w = 60  }
    )
    OmsrtHook = @(
        @{ p = 'OMSetRenderTargets\s*\(\s*UINT';                                      w = 100 }
        @{ p = '(?:hk|detour|hook)\w*OMSetRenderTargets\s*\(';                        w = 95  }
        @{ p = 'OMSetRenderTargets\s*\([^)]*ID3D11DepthStencilView';                   w = 80  }
    )
    DeviceGlobal = @(
        @{ p = '^\s*(?:inline\s+|extern\s+)?ID3D11Device\s*\*\s*(\w+)\s*(?:;|=)';     w = 90  }
        @{ p = '\bID3D11Device\s*\*\s*(\w+)\s*[;=]';                                  w = 60  }
    )
    SwapChainGlobal = @(
        @{ p = '^\s*(?:inline\s+|extern\s+)?IDXGISwapChain\s*\*\s*(\w+)\s*(?:;|=)';   w = 90  }
    )
    W2S = @(
        @{ p = '\b(?:math::)?(?:world_to_screen|WorldToScreen|w2s|W2S)\s*\(';         w = 90  }
    )
    EntityApi = @(
        @{ p = 'C_CSPlayerPawn|C_CSPlayerController';                                  w = 70  }
        @{ p = '\b\w+->players\s*\(\s*\)';                                            w = 60  }
    )
    MenuFile = @(
        @{ p = 'studioGlowEnabled';                                                   w = 100 }
        @{ p = 'studioGlow\s*\.';                                                     w = 80  }
    )
}

$hits = [ordered]@{}
foreach ($role in $roles.Keys) {
    $best = $null
    foreach ($path in $source.Keys) {
        $lines = $source[$path]
        for ($i = 0; $i -lt $lines.Count; $i++) {
            foreach ($pat in $roles[$role]) {
                if ($lines[$i] -match $pat.p) {
                    $score = $pat.w
                    if ($path -match 'present|swapchain|d3d|render|hook|overlay') { $score += 10 }
                    if (-not $best -or $score -gt $best.Score) {
                        $best = [pscustomobject]@{ Role = $role; Path = $path; Line = $i + 1; Text = $lines[$i].Trim(); Score = $score }
                    }
                    break
                }
            }
        }
    }
    if ($best) { $hits[$role] = $best }
}

# ------------------------------------------------------------------ report

Write-Host ''
Write-Host '=== glow wiring map ===' -ForegroundColor Cyan
foreach ($role in $roles.Keys) {
    if ($hits.Contains($role)) {
        $h = $hits[$role]
        Write-Host ('  {0,-15} {1}:{2}' -f $role, $h.Path.Replace($Root,'.'), $h.Line) -ForegroundColor Green
        Write-Host ('  {0,-15}   {1}' -f '', $h.Text) -ForegroundColor DarkGray
    } else {
        Write-Host ('  {0,-15} NOT FOUND' -f $role) -ForegroundColor Yellow
    }
}
Write-Host ''

if (-not $hits.Contains('PresentHook')) {
    Write-Warning 'No Present hook found. Wire glow::draw() into whichever function presents the swapchain, then re-run.'
    return
}
if (-not $hits.Contains('OmsrtHook')) {
    Write-Warning 'No OMSetRenderTargets hook found. Without it the glow has no depth and falls back to nothing.'
}

# ------------------------------------------------------------------ planning

$ops = New-Object System.Collections.Generic.List[object]

function Add-Op {
    param([string]$Path, [int]$Index, [ValidateSet('After','Before')][string]$Mode, [string[]]$Body, [string]$Tag)
    $ops.Add([pscustomobject]@{ Path = $Path; Index = $Index; Mode = $Mode; Body = $Body; Tag = $Tag })
}

function Find-BodyOpen {
    param([string[]]$Lines, [int]$From)
    for ($i = $From; $i -lt [Math]::Min($From + 12, $Lines.Count); $i++) {
        if ($Lines[$i] -match '\{') { return $i }
    }
    return -1
}

# ---- Present hook: collection + draw
$ph = $hits['PresentHook']
$pl = $source[$ph.Path]
$open = Find-BodyOpen -Lines $pl -From ($ph.Line - 1)
if ($open -lt 0) {
    Write-Warning "Could not locate the body of the Present hook at $($ph.Path):$($ph.Line). Manual insert required."
} else {
    $sig = $pl[$ph.Line - 1]
    $chainVar = if ($sig -match 'IDXGISwapChain\s*\*\s*(\w+)') { $Matches[1] } else { $null }
    $deviceVar = if ($hits.Contains('SwapChainGlobal') -or $hits.Contains('DeviceGlobal')) {
        if ($hits.Contains('DeviceGlobal')) { ($source[$hits['DeviceGlobal'].Path][$hits['DeviceGlobal'].Line - 1] -replace '.*?\*\s*(\w+).*','$1') } else { $null }
    } else { $null }

    $body = @(
        $TagOpen
        '    glow::new_frame();'
        '    if (studioGlow.enabled) {'
        '        glow::set_accent(glow_bridge_accent());'
        '        glow_bridge_collect();'
        "        glow::draw($(if($deviceVar){$deviceVar}else{'/* TODO device */'}), $(if($chainVar){$chainVar}else{'/* TODO swapchain */'}));"
        '    }'
        $TagClose
    )
    Add-Op -Path $ph.Path -Index $open -Mode After -Body $body -Tag 'present'

    if ($source[$ph.Path] -notmatch '#include\s+"glow\.hpp"') {
        Add-Op -Path $ph.Path -Index 0 -Mode Before -Body @('#include "glow.hpp"','#include "glow_bridge.hpp"') -Tag 'inc-present'
    }
    if (-not $deviceVar) {
        Write-Host '  note: no ID3D11Device global found - the draw call is left with a TODO device argument.' -ForegroundColor DarkYellow
    }
}

# ---- OMSetRenderTargets hook: depth cache
if ($hits.Contains('OmsrtHook')) {
    $oh = $hits['OmsrtHook']
    $ol = $source[$oh.Path]
    $oOpen = Find-BodyOpen -Lines $ol -From ($oh.Line - 1)
    $osig = $ol[$oh.Line - 1]
    $dsvVar = if ($osig -match 'ID3D11DepthStencilView\s*\*\s*(\w+)') { $Matches[1] } else { $null }
    $ctxVar = if ($osig -match 'ID3D11DeviceContext\s*\*\s*(\w+)') { $Matches[1] } else { 'nullptr' }

    if ($oOpen -ge 0 -and $dsvVar) {
        Add-Op -Path $oh.Path -Index $oOpen -Mode After -Tag 'omsrt' -Body @(
            $TagOpen
            "    glow::on_depth_bound($ctxVar, $dsvVar);"
            $TagClose
        )
        if ($source[$oh.Path] -notmatch '#include\s+"glow\.hpp"') {
            Add-Op -Path $oh.Path -Index 0 -Mode Before -Body @('#include "glow.hpp"') -Tag 'inc-omsrt'
        }
    } else {
        Write-Warning "Could not isolate the DSV parameter in the OMSetRenderTargets hook at $($oh.Path):$($oh.Line). Add glow::on_depth_bound(ctx, dsv); manually."
    }
}

# ---- menu file: needs the config header
if ($hits.Contains('MenuFile')) {
    $mf = $hits['MenuFile']
    if ($source[$mf.Path] -notmatch '#include\s+"glow\.hpp"') {
        Add-Op -Path $mf.Path -Index 0 -Mode Before -Body @('#include "glow.hpp"') -Tag 'inc-menu'
    }
}

# ------------------------------------------------------------------ apply

if (-not $Apply) {
    Write-Host 'Dry run. Planned insertions:' -ForegroundColor Cyan
    foreach ($o in $ops) { Write-Host ('  [{0}] {1} @ line {2}' -f $o.Tag, $o.Path.Replace($Root,'.'), ($o.Index + 1)) }
    Write-Host ''
    Write-Host 'Re-run with -Apply to write.' -ForegroundColor Cyan
    return
}

$featurePath = Join-Path $Root $FeatureDir
if (-not (Test-Path -LiteralPath $featurePath)) {
    New-Item -ItemType Directory -Path $featurePath -Force | Out-Null
}

$bridgeHpp = Join-Path $featurePath 'glow_bridge.hpp'
$bridgeCpp = Join-Path $featurePath 'glow_bridge.cpp'

$hppText = @'
#pragma once
#include "imgui.h"

// Filled in by the glow pass every frame.
void   glow_bridge_collect();
ImVec4 glow_bridge_accent();
'@

$cppText = @'
#include "glow_bridge.hpp"
#include "glow.hpp"

// TODO(glow): replace with your own entity iteration. The body below assumes
// common CS2 SDK names - adjust the accessors to match your cheat.
void glow_bridge_collect() {
    /*
    for (auto* pawn : g_entity_system->players()) {
        if (!pawn->is_alive() || pawn->team() == g_local->team()) continue;

        float corners[8][3];
        pawn->oriented_bounds(corners);

        glow::Target target;
        if (glow::build_target(corners, [](const float p[3], float& x, float& y, float& z) {
                return math::world_to_screen({ p[0], p[1], p[2] }, x, y, z);
            }, target))
            glow::submit(target);
    }
    */
}

ImVec4 glow_bridge_accent() {
    // TODO(glow): return your theme accent, e.g. return theme::accent;
    return ImVec4(0.55f, 0.86f, 1.00f, 1.00f);
}
'@

foreach ($pair in @(@{ P = $bridgeHpp; T = $hppText }, @{ P = $bridgeCpp; T = $cppText })) {
    if ((Test-Path -LiteralPath $pair.P) -and -not $Force) {
        Write-Host "  skip (exists): $($pair.P.Replace($Root,'.'))" -ForegroundColor DarkYellow
        continue
    }
    [System.IO.File]::WriteAllText($pair.P, $pair.T)
    Write-Host "  wrote $($pair.P.Replace($Root,'.'))" -ForegroundColor Green
}

$byFile = $ops | Group-Object -Property Path
foreach ($group in $byFile) {
    $path = $group.Name
    $lines = [System.Collections.Generic.List[string]]::new()
    foreach ($l in $source[$path]) { $lines.Add($l) }

    foreach ($op in ($group.Group | Sort-Object -Property Index -Descending)) {
        if ($lines -match [regex]::Escape($TagOpen) -and $op.Tag -like 'present*') { continue }
        $at = if ($op.Mode -eq 'After') { $op.Index + 1 } else { $op.Index }
        $lines.InsertRange($at, [string[]]$op.Body)
    }

    if (-not $NoBackup) {
        Copy-Item -LiteralPath $path -Destination "$path.$stamp.glowbak" -Force
    }
    [System.IO.File]::WriteAllLines($path, $lines)
    Write-Host "  patched $($path.Replace($Root,'.')) (+$($group.Count) block(s))" -ForegroundColor Green
}

# ------------------------------------------------------------------ verify

Write-Host ''
Write-Host '=== verification ===' -ForegroundColor Cyan
$checks = @(
    @{ Name = 'glow::draw call site';    Pattern = 'glow::draw\s*\(';           Want = $true }
    @{ Name = 'depth capture call site'; Pattern = 'glow::on_depth_bound\s*\('; Want = $true }
    @{ Name = 'bridge collection body';  Pattern = 'pawn->oriented_bounds';     Want = $true }
    @{ Name = 'bridge files present';    Pattern = $null;                       Want = $true }
)
foreach ($c in $checks) {
    if (-not $c.Pattern) {
        $ok = (Test-Path -LiteralPath $bridgeHpp) -and (Test-Path -LiteralPath $bridgeCpp)
    } else {
        $ok = [bool](Get-ChildItem -LiteralPath $Root -Recurse -File -Include *.cpp,*.hpp,*.h |
            Where-Object { $_.FullName -notmatch $skipDir } |
            Select-String -Pattern $c.Pattern -List)
    }
    $mark = if ($ok -eq $c.Want) { 'PASS' } else { 'FAIL' }
    $colour = if ($ok -eq $c.Want) { 'Green' } else { 'Red' }
    Write-Host ("  {0}  {1}" -f $mark, $c.Name) -ForegroundColor $colour
}

Write-Host ''
Write-Host 'Remaining manual steps:' -ForegroundColor Yellow
Write-Host '  1. Uncomment and adapt the loop in glow_bridge.cpp to your entity API.'
Write-Host '  2. Return your real accent colour from glow_bridge_accent().'
Write-Host '  3. Call glow::init(device, swapchain) once, and glow::shutdown() on unload.'
Write-Host '  4. Add glow.hpp / glow.cpp / glow_bridge.cpp to the project and build.'