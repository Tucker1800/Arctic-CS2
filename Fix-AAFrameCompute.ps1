<#
.SYNOPSIS  Un-gate AA, compute the fake every frame, and report hook state.
.DESCRIPTION
  1. RageMenu.hpp (line-based): removes BeginDisabled(!settings.enabled) around the
     AA enable checkbox so AA can be enabled with the ragebot off. That gate is why
     aaValid stayed 0.
  2. RageBot.hpp: inserts an AA-FRAME-COMPUTE block at the top of ApplyVisualFrame
     that computes the fake inline (no dependency on Tick or ComputeAntiAim), and
     logs once every 5s if the view angles cannot be read.
  3. Rewrites NeedsFrameHook to cover every rage feature that needs the hook.
  4. Calls AutoscopeTick from ApplyVisualFrame when that helper exists.
  5. Prints original()/CommandScope/OnCreateMove counts so we stop guessing which
     detour is live.
.PARAMETER Root    Repo root (defaults to cwd).
.PARAMETER DryRun  Report only.
#>
[CmdletBinding()]
param([string]$Root = (Get-Location).Path, [switch]$DryRun)
$ErrorActionPreference = 'Stop'

function RF([string]$rel) {
    $p = $rel
    if (-not [IO.Path]::IsPathRooted($p)) { $p = Join-Path $Root $rel }
    if (-not (Test-Path -LiteralPath $p)) { throw "Not found: $p" }
    return (Resolve-Path -LiteralPath $p).Path
}
function Split-Lines([string]$s) { return ,([System.Collections.Generic.List[string]]($s -split "\r?\n")) }
function Join-Lines([System.Collections.Generic.List[string]]$l, [string]$nl) { return ($l -join $nl) }

$menuPath = RF 'src\rage\RageMenu.hpp'
$ragePath = RF 'src\rage\RageBot.hpp'
$movePath = RF 'src\movement\BunnyHop.cpp'
$changes  = New-Object System.Collections.Generic.List[string]

# ======================= 1) un-gate AA enable =======================
$mraw = [IO.File]::ReadAllText($menuPath)
$nlM  = if ($mraw.Contains("`r`n")) { "`r`n" } else { "`n" }
$ml   = Split-Lines $mraw

$cardStart = -1; $cardEnd = -1; $ai = -1
for ($i = 0; $i -lt $ml.Count; $i++) {
    if ($cardStart -lt 0 -and $ml[$i] -match 'beginCard\("##rageAntiAim"') { $cardStart = $i; continue }
    if ($cardStart -ge 0 -and $ml[$i] -match 'endCard\(\)') { $cardEnd = $i; break }
}
if ($cardStart -ge 0 -and $cardEnd -gt $cardStart) {
    for ($i = $cardStart; $i -le $cardEnd; $i++) {
        if ($ml[$i] -match 'api\.check\("rageAntiAim"') { $ai = $i; break }
    }
}
if ($ai -ge 0) {
    $removeAt = New-Object System.Collections.Generic.List[int]
    for ($j = $ai - 1; $j -ge [Math]::Max($cardStart, $ai - 4); $j--) {
        if ($ml[$j] -match 'BeginDisabled\(\s*!\s*settings\.enabled\s*\)\s*;') { $removeAt.Add($j); break }
        if ($ml[$j] -match 'api\.check|BeginDisabled') { break }
    }
    for ($j = $ai; $j -le [Math]::Min($cardEnd, $ai + 10); $j++) {
        if ($ml[$j] -match '^\s*ImGui::EndDisabled\(\)\s*;') { $removeAt.Add($j); break }
    }
    if ($removeAt.Count -gt 0) {
        foreach ($x in ($removeAt | Sort-Object -Descending)) { $ml.RemoveAt($x) }
        $changes.Add("RageMenu: AA enable no longer gated on the ragebot")
    } else {
        Write-Host '  [~ ] AA enable gate already removed (or pattern changed)' -ForegroundColor Yellow
    }
} else {
    Write-Host '  [!] could not locate BeginCard("##rageAntiAim") / rageAntiAim check' -ForegroundColor Yellow
}

# ======================= 2) AA-FRAME-COMPUTE =======================
$traw = [IO.File]::ReadAllText($ragePath)
$nlR  = if ($traw.Contains("`r`n")) { "`r`n" } else { "`n" }
$rl   = Split-Lines $traw

if ($traw -notmatch 'AA-FRAME-COMPUTE') {
    $fnLine = -1
    for ($i = 0; $i -lt $rl.Count; $i++) {
        if ($rl[$i] -match 'inline\s+void\s+ApplyVisualFrame\s*\(') { $fnLine = $i; break }
    }
    if ($fnLine -lt 0) {
        Write-Host '  [!] ApplyVisualFrame not found' -ForegroundColor Yellow
    } else {
        # find the opening brace line of the function
        $braceLine = -1
        for ($i = $fnLine; $i -lt [Math]::Min($rl.Count, $fnLine + 6); $i++) {
            if ($rl[$i].Contains('{')) { $braceLine = $i; break }
        }
        if ($braceLine -lt 0) {
            Write-Host '  [!] could not find ApplyVisualFrame opening brace' -ForegroundColor Yellow
        } else {
            $block = @'
    // AA-FRAME-COMPUTE: build the fake every frame, independent of rage::Tick.
    // Tick can early-return on a missing entity list, which left aaValid=0 and
    // made anti-aim look dead while the frame hook was running fine.
    if (settings.antiAim || settings.aaAlwaysOn) {
        const auto ao = runtime_offsets::Current();
        if (ao && ao->client) {
            float cp = 0.f, cy = 0.f;
            bool have = ReadViewAngles(*ao, cp, cy);
            if (!have && g_haveReal) { cp = g_realPitch; cy = g_realYaw; have = true; }
            if (have) {
                Vec3 ae{};
                const Fields af(*ao);
                const uintptr_t al = LocalPawn(*ao);
                if (al) EyeOf(af, al, ae);
                float fp = cp;
                switch (settings.pitchMode) {
                case PitchDown: fp = settings.pitchValue; break;
                case PitchUp: fp = -settings.pitchValue; break;
                case PitchZero: fp = 0.f; break;
                case PitchFake: fp = 89.f; break;
                default: break;
                }
                g_fakePitch.store(fp, std::memory_order_relaxed);
                g_fakeYaw.store(AntiAimYaw(cy, ae), std::memory_order_relaxed);
                g_fakeValid.store(true, std::memory_order_relaxed);
            } else {
                static ULONGLONG aaProbeAt = 0;
                const auto now = GetTickCount64();
                if (now - aaProbeAt > 5000) {
                    aaProbeAt = now;
                    try {
                        std::ofstream f(kDiagPath, std::ios::app);
                        if (f) f << "aa: enabled but view angles unreadable\n";
                    } catch (...) {}
                }
            }
        }
    }
'@
            $blockLines = @($block -split "`r?`n")
            $fmt = @()
            foreach ($ln in $blockLines) { $fmt += $ln.Replace("`n", "") }
            $insertAt = $braceLine + 1
            for ($k = $fmt.Count - 1; $k -ge 0; $k--) { $rl.Insert($insertAt, $fmt[$k]) }
            $changes.Add('RageBot: AA-FRAME-COMPUTE inserted into ApplyVisualFrame')
        }
    }
}

# ======================= 3) NeedsFrameHook =======================
$nraw = $rl -join $nlR
if ($nraw -match 'inline\s+bool\s+NeedsFrameHook\s*\(') {
    $start = -1; $end = -1
    for ($i = 0; $i -lt $rl.Count; $i++) {
        if ($rl[$i] -match 'inline\s+bool\s+NeedsFrameHook\s*\(') {
            $start = $i
            for ($k = $i; $k -lt $rl.Count; $k++) {
                if ($rl[$k].Contains('}')) { $end = $k; break }
            }
            break
        }
    }
    if ($start -ge 0 -and $end -gt $start) {
        for ($k = $end; $k -ge $start; $k--) { $rl.RemoveAt($k) }
        $rl.Insert($start, 'inline bool NeedsFrameHook() {')
        $rl.Insert($start + 1, '    return settings.antiAim || settings.aaAlwaysOn || settings.noRecoil || settings.noSpread || settings.autoscope;')
        $rl.Insert($start + 2, '}')
        $changes.Add('RageBot: NeedsFrameHook covers AA / recoil / spread / autoscope')
    }
}

# ======================= 4) AutoscopeTick call =======================
$nraw2 = $rl -join $nlR
if (($nraw2 -match 'inline\s+void\s+AutoscopeTick\s*\(') -and ($nraw2 -notmatch 'if\s*\(settings\.autoscope\)\s*AutoscopeTick\(\)')) {
    for ($i = 0; $i -lt $rl.Count; $i++) {
        if ($rl[$i] -match 'inline\s+void\s+ApplyVisualFrame\s*\(') {
            for ($k = $i; $k -lt [Math]::Min($rl.Count, $i + 6); $k++) {
                if ($rl[$k].Contains('{')) {
                    $rl.Insert($k + 1, '    if (settings.autoscope) AutoscopeTick();')
                    $changes.Add('RageBot: Auto scope driven from the frame hook')
                    break
                }
            }
            break
        }
    }
}

# ======================= write =======================
$mnew = Join-Lines $ml $nlM
$rnew = Join-Lines $rl $nlR

$changes | ForEach-Object { Write-Host "  - $_" }
if ($changes.Count -eq 0) { Write-Host '  (no changes detected)' -ForegroundColor Yellow }

if ($DryRun) { Write-Host "`nDry run - nothing written." -ForegroundColor Cyan }
else {
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    if ($mnew -cne $mraw) {
        Copy-Item -LiteralPath $menuPath -Destination ("{0}.{1}.bak" -f $menuPath, $stamp) -Force
        [IO.File]::WriteAllText($menuPath, $mnew, (New-Object System.Text.UTF8Encoding($false)))
        Write-Host ("Patched {0}" -f $menuPath) -ForegroundColor Green
    }
    if ($rnew -cne $traw) {
        Copy-Item -LiteralPath $ragePath -Destination ("{0}.{1}.bak" -f $ragePath, $stamp) -Force
        [IO.File]::WriteAllText($ragePath, $rnew, (New-Object System.Text.UTF8Encoding($false)))
        Write-Host ("Patched {0}" -f $ragePath) -ForegroundColor Green
    }
}

# ======================= report =======================
Write-Host "`nRageBot checks:" -ForegroundColor Cyan
$v = [IO.File]::ReadAllText($ragePath)
foreach ($k in @(
    @{n='AA-FRAME-COMPUTE'; p='AA-FRAME-COMPUTE'},
    @{n='ApplyVisualFrame'; p='inline\s+void\s+ApplyVisualFrame\s*\('},
    @{n='CommandScope';     p='struct\s+CommandScope'},
    @{n='NoSpreadWrite';    p='inline\s+void\s+NoSpreadWrite\s*\('},
    @{n='ReadPunch';        p='inline\s+bool\s+ReadPunch\s*\('}
)) {
    $c = ([regex]::Matches($v, $k.p)).Count
    if ($c -ge 1) { Write-Host ("  OK {0} ({1})" -f $k.n, $c) -ForegroundColor Green }
    else { Write-Host ("  [!!] {0} missing" -f $k.n) -ForegroundColor Red }
}

Write-Host "`nBunnyHop.cpp state:" -ForegroundColor Cyan
$b = [IO.File]::ReadAllText($movePath)
$orig  = ([regex]::Matches($b, 'original\s*\(')).Count
$scope = ([regex]::Matches($b, 'rage::CommandScope')).Count
$oncm  = ([regex]::Matches($b, 'void\s+__fastcall\s+OnCreateMove')).Count
$curcm = ([regex]::Matches($b, 'CurrentCreateMove')).Count
Write-Host ("  bytes            : {0}" -f $b.Length)
Write-Host ("  original( count  : {0}" -f $orig)
Write-Host ("  CommandScope     : {0}" -f $scope)
Write-Host ("  OnCreateMove def : {0}" -f $oncm)
Write-Host ("  CurrentCreateMove: {0}" -f $curcm)
if ($orig -eq 0) {
    Write-Host '  [!!] NO original(...) call - BunnyHop.cpp is damaged, restore a .bak' -ForegroundColor Red
} elseif ($scope -eq 0) {
    Write-Host '  [!!] v6 scope NOT applied - AA / no spread cannot reach the command' -ForegroundColor Red
    Write-Host '       run .\Fix-RageV6.ps1' -ForegroundColor Yellow
} else {
    Write-Host '  OK: command scope present' -ForegroundColor Green
}
