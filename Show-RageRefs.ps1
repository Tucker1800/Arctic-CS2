$ErrorActionPreference = 'Stop'

function Find-RepoFile {
  param([string]$Relative)
  $root = $PSScriptRoot
  if ([string]::IsNullOrEmpty($root)) { $root = (Get-Location).Path }
  $tries = @(
    (Join-Path $root $Relative),
    (Join-Path 'C:\Users\Owner\Documents\Cheating\Arctic-CS2' $Relative)
  )
  foreach ($t in $tries) {
    if (Test-Path -LiteralPath $t) { return (Resolve-Path -LiteralPath $t).Path }
  }
  return $null
}

function Show-Defs {
  param([string[]]$Lines, [string]$Name)
  $reDef = '^\s*(inline\s+)?[A-Za-z_][\w:<>,\.\*&\s]*?[\s\*&]+' + [regex]::Escape($Name) + '\s*\('
  $defs = 0
  $rows = New-Object System.Collections.ArrayList
  for ($i = 0; $i -lt $Lines.Count; $i++) {
    if (-not $Lines[$i].Contains($Name)) { continue }
    $trim = $Lines[$i].Trim()
    $isDef = [regex]::IsMatch($trim, $reDef)
    if ($isDef) { $defs++ }
    $tag = 'use'
    if ($isDef) { $tag = 'DEF' }
    [void]$rows.Add(("  {0,5}  {1,-3}  {2}" -f ($i + 1), $tag, $trim))
  }
  $color = 'Green'
  if ($defs -eq 0) { $color = 'Yellow' }
  if ($defs -gt 1)  { $color = 'Red' }
  Write-Host ("{0,-24} defs={1}  refs={2}" -f $Name, $defs, $rows.Count) -ForegroundColor $color
  $n = 0
  foreach ($r in $rows) {
    if ($n -ge 10) { Write-Host "        ... truncated"; break }
    Write-Host $r
    $n++
  }
}

function Count-Text {
  param([string[]]$Lines, [string]$Needle)
  $c = 0
  foreach ($l in $Lines) { if ($l.Contains($Needle)) { $c++ } }
  Write-Host ("{0,-24} occurrences={1}" -f $Needle, $c) -ForegroundColor Cyan
  return $c
}

# ---------- RageBot.hpp ----------
$p1 = Find-RepoFile 'src\rage\RageBot.hpp'
if ($null -eq $p1) { Write-Host '[!!] RageBot.hpp not found - run from the repo root' -ForegroundColor Red; exit 1 }

$fi1 = Get-Item -LiteralPath $p1
$h1  = (Get-FileHash -LiteralPath $p1 -Algorithm MD5).Hash
$L1  = @(Get-Content -LiteralPath $p1)
Write-Host '================ RageBot.hpp ================' -ForegroundColor White
Write-Host ("Path     : {0}" -f $p1)
Write-Host ("Bytes    : {0}" -f $fi1.Length)
Write-Host ("Modified : {0}" -f $fi1.LastWriteTime)
Write-Host ("MD5      : {0}" -f $h1)
Write-Host ("Lines    : {0}" -f $L1.Count)
Write-Host '--- first 2 ---'
for ($i = 0; $i -lt [Math]::Min(2, $L1.Count); $i++) { Write-Host ("{0,5}| {1}" -f ($i + 1), $L1[$i]) }
Write-Host '--- last 2 ---'
for ($i = [Math]::Max(0, $L1.Count - 2); $i -lt $L1.Count; $i++) { Write-Host ("{0,5}| {1}" -f ($i + 1), $L1[$i]) }
Write-Host ''

$canon = @('ReadPunch','NoSpreadWrite','AaActiveNow','BeforeCommand','ApplyPreCommandAngles','RestoreLocalView','AutoscopeTick','ApplyVisualFrame','CmdAnglesPointer','CmdInlineAnglesOffset','ApplyCommandAngles','NeedsFrameHook')
foreach ($s in $canon) { Show-Defs -Lines $L1 -Name $s }

$dead = @('WriteZeroPunch','ResolveSpreadField','CmdViewAnglesOffset')
Write-Host ''
Write-Host '--- legacy names (must all be 0) ---' -ForegroundColor Cyan
foreach ($s in $dead) { Show-Defs -Lines $L1 -Name $s }

$structDefs = 0
for ($i = 0; $i -lt $L1.Count; $i++) {
  if ($L1[$i] -match '^\s*struct\s+CommandScope\b') { $structDefs++; Write-Host ("  {0,5}  DEF  {1}" -f ($i + 1), $L1[$i].Trim()) }
}
$sc = 'Green'; if ($structDefs -ne 1) { $sc = 'Red' }
Write-Host ("struct CommandScope        defs={0}  (must be exactly 1)" -f $structDefs) -ForegroundColor $sc

# ---------- BunnyHop.cpp ----------
$p2 = Find-RepoFile 'src\movement\BunnyHop.cpp'
if ($null -eq $p2) { Write-Host '[!!] BunnyHop.cpp not found' -ForegroundColor Red; exit 1 }

$fi2 = Get-Item -LiteralPath $p2
$h2  = (Get-FileHash -LiteralPath $p2 -Algorithm MD5).Hash
$L2  = @(Get-Content -LiteralPath $p2)
Write-Host ''
Write-Host '================ BunnyHop.cpp ================' -ForegroundColor White
Write-Host ("Path     : {0}" -f $p2)
Write-Host ("Bytes    : {0}" -f $fi2.Length)
Write-Host ("Modified : {0}" -f $fi2.LastWriteTime)
Write-Host ("MD5      : {0}" -f $h2)
Write-Host ("Lines    : {0}" -f $L2.Count)
Write-Host ''

$nOrig  = Count-Text -Lines $L2 -Needle 'original('
$nScope = Count-Text -Lines $L2 -Needle 'CommandScope'
[void](Count-Text -Lines $L2 -Needle 'OnCreateMove')
[void](Count-Text -Lines $L2 -Needle 'CurrentCreateMove')
[void](Count-Text -Lines $L2 -Needle 'Maintain')
[void](Count-Text -Lines $L2 -Needle 'ApplyCommandAngles')
[void](Count-Text -Lines $L2 -Needle 'RestoreLocalView')

Write-Host ''
if ($nOrig -eq 0) {
  Write-Host '[!!] original( count is 0 - BunnyHop.cpp detour body is damaged, restore the newest .bak' -ForegroundColor Red
} elseif ($nOrig -eq $nScope) {
  Write-Host ('[OK] original( == CommandScope ({0}) - every detour call is wrapped exactly once' -f $nOrig) -ForegroundColor Green
} else {
  Write-Host ('[!!] original( = {0} but CommandScope = {1} - mismatch, re-run Fix-RageClean.ps1 once' -f $nOrig, $nScope) -ForegroundColor Yellow
}
