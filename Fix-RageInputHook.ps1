<#
.SYNOPSIS  Install the CreateMove hook when rage needs it, not only for bhop.
.DESCRIPTION Adds rage::NeedsInputHook() usage to Maintain() so AA / no recoil /
             no spread install the input hook with bhop off.
.PARAMETER Root    Repo root (defaults to cwd).
.PARAMETER DryRun  Report only.
#>
[CmdletBinding()]
param([string]$Root = (Get-Location).Path, [switch]$DryRun)
$ErrorActionPreference = 'Stop'
$rage = Join-Path $Root 'src\rage\RageBot.hpp'
$move = Join-Path $Root 'src\movement\BunnyHop.cpp'
$rage = (Resolve-Path -LiteralPath $rage).Path
$move = (Resolve-Path -LiteralPath $move).Path

# add NeedsInputHook next to NeedsFrameHook
$r = [IO.File]::ReadAllText($rage)
if ($r -notmatch 'NeedsInputHook') {
    $r = [regex]::Replace($r, '(?m)^([ \t]*inline\s+bool\s+NeedsFrameHook\(\)\s*\{)',
        'inline bool NeedsInputHook() { return settings.antiAim || settings.aaAlwaysOn || settings.noRecoil || settings.noSpread; }' + "`n" + '$1')
}

$b = [IO.File]::ReadAllText($move)
$bOrig = $b
$needle = 'if (!requested.load()) {'
if ($b.Contains($needle) -and $b -notmatch 'NeedsInputHook') {
    $b = $b.Replace($needle, 'if (!requested.load() && !rage::NeedsInputHook()) {')
}

if ($DryRun) {
    Write-Host 'Dry run: add NeedsInputHook and gate Maintain on it.' -ForegroundColor Cyan
    return
}
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
if ($r -cne [IO.File]::ReadAllText($rage)) {
    Copy-Item -LiteralPath $rage -Destination ("{0}.{1}.bak" -f $rage, $stamp) -Force
    [IO.File]::WriteAllText($rage, $r, (New-Object System.Text.UTF8Encoding($false)))
    Write-Host ('Patched {0}' -f $rage) -ForegroundColor Green
}
if ($b -cne $bOrig) {
    Copy-Item -LiteralPath $move -Destination ("{0}.{1}.bak" -f $move, $stamp) -Force
    [IO.File]::WriteAllText($move, $b, (New-Object System.Text.UTF8Encoding($false)))
    Write-Host ('Patched {0}' -f $move) -ForegroundColor Green
}
