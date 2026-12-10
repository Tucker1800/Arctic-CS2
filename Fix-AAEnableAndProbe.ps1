<#
.SYNOPSIS  Make AA enable reachable, compute the fake from the frame hook, and
           verify the v6 command scope is actually in BunnyHop.cpp.
.DESCRIPTION
  1. RageMenu.hpp: removes the ragebot gate around the AA enable checkbox so AA
     can be turned on with the ragebot off.
  2. RageBot.hpp: ensures ApplyVisualFrame computes the fake whenever AA is
     enabled, and writes a rate-limited diagnostic when it cannot.
  3. Reports whether CommandScope / original-wrap exist in BunnyHop.cpp.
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
$menuPath = RF 'src\rage\RageMenu.hpp'
$ragePath = RF 'src\rage\RageBot.hpp'
$movePath = RF 'src\movement\BunnyHop.cpp'
$changes = @()

# ---------- 1) ungate the AA enable checkbox ----------
$m = [IO.File]::ReadAllText($menuPath)
$mOrig = $m
$pattern = '(?ms)ImGui::BeginDisabled\(!settings\.enabled\);\s*\r?\n(\s*)api\.check\("rageAntiAim".*?ImGui::EndDisabled\(\);)'
$mm = [regex]::Match($m, $pattern)
if ($mm.Success -and $mm.Value -notmatch 'std::string') {
    $inner = $mm.Groups[1].Value
    $replacement = ($mm.Value -replace 'ImGui::BeginDisabled\(!settings\.enabled\);\s*\r?\n', '')
    $replacement = $replacement -replace 'ImGui::EndDisabled\(\);', ''
    $m = $m.Substring(0, $mm.Index) + $replacement + $m.Substring($mm.Index + $mm.Length)
    $changes += 'RageMenu: AA enable no longer gated on the ragebot'
}

# ---------- 2) frame-hook fake computation + probe ----------
$t = [IO.File]::ReadAllText($ragePath)
$nl = if ($t.Contains("`r`n")) { "`r`n" } else { "`n" }
$tOrig = $t

if ($t -notmatch 'AA-FRAME-COMPUTE') {
    $fn = [regex]::Match($t, 'inline\s+void\s+ApplyVisualFrame\s*\(')
    if ($fn.Success) {
        $i = $t.IndexOf('{', $fn.Index)
        $d = 0; $end = -1
        for ($k = $i; $k -lt $t.Length; $k++) {
            $c = $t[$k]
            if ($c -eq '{') { $d++ } elseif ($c -eq '}') { $d--; if ($d -eq 0) { $end = $k + 1; break } }
        }
        if ($end -gt 0) {
            $head = @'
inline void ApplyVisualFrame() {
    // AA-FRAME-COMPUTE: compute the fake here every frame so it does not depend
    // on rage::Tick reaching ComputeAntiAim. Tick can early-return on a missing
    // entity list, which left aaValid=0 and made AA look dead.
    {
        const auto fo = runtime_offsets::Current();
        if (fo && fo->client) {
            const Fields ff(*fo);
            const uintptr_t fl = LocalPawn(*fo);
            if (fl && (settings.antiAim || settings.aaAlwaysOn)) {
                Vec3 eye{};
                if (EyeOf(ff, fl, eye)) ComputeAntiAim(*fo, eye);
                static ULONGLONG lastProbe = 0;
                const auto now = GetTickCount64();
                if (!g_fakeValid.load(std::memory_order_relaxed) && now - lastProbe > 5000) {
                    lastProbe = now;
                    try {
                        std::ofstream f(kDiagPath, std::ios::app);
                        if (f) f << "aa: enabled but fake invalid (antiAim=" << settings.antiAim
                                 << " alwaysOn=" << settings.aaAlwaysOn << ")\n";
                    } catch (...) {}
                }
            }
        }
    }
'@
            $head = $head.Replace("`r`n", "`n").Replace("`n", $nl)
            $t = $t.Substring(0, $fn.Index) + $head + $t.Substring($i + 1)
            $changes += 'RageBot: frame-hook fake computation + invalid-fake probe'
        }
    } else {
        Write-Host '  [!] ApplyVisualFrame not found' -ForegroundColor Yellow
    }
}

if ($DryRun) {
    $changes | ForEach-Object { Write-Host "  - $_" }
    return
}

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
if ($m -cne $mOrig) {
    Copy-Item -LiteralPath $menuPath -Destination ("{0}.{1}.bak" -f $menuPath, $stamp) -Force
    [IO.File]::WriteAllText($menuPath, $m, (New-Object System.Text.UTF8Encoding($false)))
    Write-Host ("Patched {0}" -f $menuPath) -ForegroundColor Green
}
if ($t -cne $tOrig) {
    Copy-Item -LiteralPath $ragePath -Destination ("{0}.{1}.bak" -f $ragePath, $stamp) -Force
    [IO.File]::WriteAllText($ragePath, $t, (New-Object System.Text.UTF8Encoding($false)))
    Write-Host ("Patched {0}" -f $ragePath) -ForegroundColor Green
}
$changes | ForEach-Object { Write-Host "  - $_" }

# ---------- 3) report what BunnyHop actually contains ----------
Write-Host "`nBunnyHop.cpp state:" -ForegroundColor Cyan
$b = [IO.File]::ReadAllText($movePath)
Write-Host ("  bytes            : {0}" -f $b.Length)
Write-Host ("  original( count  : {0}" -f ([regex]::Matches($b, 'original\s*\(')).Count)
Write-Host ("  CommandScope     : {0}" -f ([regex]::Matches($b, 'rage::CommandScope')).Count)
Write-Host ("  OnCreateMove def : {0}" -f ([regex]::Matches($b, 'void\s+__fastcall\s+OnCreateMove')).Count)
Write-Host ("  CurrentCreateMove: {0}" -f ([regex]::Matches($b, 'CurrentCreateMove')).Count)
if (([regex]::Matches($b, 'rage::CommandScope')).Count -eq 0) {
    Write-Host "  [!!] v6 scope NOT applied - run Fix-RageV6.ps1 before rebuilding" -ForegroundColor Red
}
Select-String -Path $movePath -Pattern 'original\s*\(|CommandScope' | Select-Object LineNumber, Line | Format-Table -AutoSize -Wrap
