#Requires -Version 5.1
[CmdletBinding()]
param([string]$Root = '')
$ErrorActionPreference = 'Stop'
if ([string]::IsNullOrWhiteSpace($Root)) {
    if (-not [string]::IsNullOrWhiteSpace($PSScriptRoot)) { $Root = $PSScriptRoot }
    elseif (-not [string]::IsNullOrWhiteSpace($MyInvocation.MyCommand.Path)) {
        $Root = Split-Path -Path $MyInvocation.MyCommand.Path -Parent
    } else { $Root = (Get-Location).Path }
}
$Root = (Resolve-Path -Path $Root).Path.TrimEnd('\', '/')

function Read-Rel([string]$rel) {
    $p = Join-Path -Path $Root -ChildPath $rel
    if (-not (Test-Path -LiteralPath $p)) { return $null }
    return (New-Object System.Text.UTF8Encoding($false, $false)).GetString([System.IO.File]::ReadAllBytes($p))
}

$rt  = Read-Rel 'src/runtime/InternalRuntime.cpp'
$bot = Read-Rel 'src/rage/RageBot.hpp'

Write-Host "=== InternalRuntime.cpp ==="
$i = 0
foreach ($line in ($rt -split "`n")) {
    $i++
    if ($line -match 'camera_runtime::SetOptions') {
        $live = if ($line -match 'misc\.cameraFov') { '[LIVE]' } else { '      ' }
        Write-Host ("  L{0} {1} {2}" -f $i, $live, $line.Trim())
    }
}
$tickLines = @()
$i = 0
foreach ($line in ($rt -split "`n")) {
    $i++
    if ($line -match 'rage::Tick\(\);') {
        $tickLines += $i
        Write-Host ("  L{0} [TICK] {1}" -f $i, $line.Trim())
    }
}
Write-Host ("  includes RageBot.hpp : {0}" -f ($rt -match '#include\s+"src/rage/RageBot\.hpp"'))
Write-Host ("  rage::Tick count      : {0}  at lines {1}" -f $tickLines.Count, ($tickLines -join ', '))

Write-Host "`n=== RageBot.hpp ==="
$facts = [ordered]@{
    'bool occlusionOk count'   = ([regex]::Matches($bot, 'bool occlusionOk')).Count
    'heartbeat block'          = $bot.Contains('rage-heartbeat.txt')
    'early anti-aim'           = $bot.Contains('Anti-aim is independent of targets')
    'Diagnose()'               = $bot.Contains('inline void Diagnose()')
    'ScoreStride()'            = $bot.Contains('inline int ScoreStride')
    'ResolveStride()'          = $bot.Contains('inline uintptr_t ResolveStride')
    'stride candidates'        = $bot.Contains('{0x78, 0x70, 0x80}')
    'CurrentYaw()'             = $bot.Contains('inline float CurrentYaw()')
    'CurrentFov()'             = $bot.Contains('inline float CurrentFov()')
    'KeyDownNow()'             = $bot.Contains('inline bool KeyDownNow')
    'toggleLatched'            = $bot.Contains('toggleLatched')
    'inline g_status'          = $bot.Contains('inline std::atomic<const char*> g_status')
    'no ${1} artifacts'        = (-not $bot.Contains('${1}'))
    'line count'               = ($bot -split "`n").Count
}
foreach ($k in $facts.Keys) { Write-Host ("  {0,-24}: {1}" -f $k, $facts[$k]) }

Write-Host "`n=== verdict ==="
$liveLine = 0
$i = 0
foreach ($line in ($rt -split "`n")) {
    $i++
    if ($line -match 'camera_runtime::SetOptions' -and $line -match 'misc\.cameraFov') { $liveLine = $i }
}
if ($tickLines.Count -eq 1 -and $liveLine -gt 0 -and $tickLines[0] -gt $liveLine -and ($tickLines[0] - $liveLine) -lt 12) {
    Write-Host "  CALL SITE OK - rage::Tick() is on the per-frame path" -ForegroundColor Green
} elseif ($tickLines.Count -eq 0) {
    Write-Host "  NOT WIRED - rage::Tick() absent; run Fix-RageTickSite.ps1 -Fix" -ForegroundColor Red
} elseif ($liveLine -eq 0) {
    Write-Host "  live SetOptions not found - call site may be in another file" -ForegroundColor Yellow
} else {
    Write-Host ("  MISPLACED - Tick at L{0}, live SetOptions at L{1}" -f $tickLines[0], $liveLine) -ForegroundColor Yellow
}
