param([switch]$SkipBuild)
$ErrorActionPreference = 'Continue'
$root = (Get-Location).Path
$report = Join-Path $root 'grenade-triage.txt'
$sb = New-Object System.Text.StringBuilder
function W([string]$t) { Write-Host $t; [void]$sb.AppendLine($t) }
function H([string]$t) { W ''; W ('=== ' + $t + ' ===') }

H 'repo'
W "root: $root"
W "time: $(Get-Date -Format o)"

H 'file markers'
$checks = @(
  @('src\grenades\grenade_prediction.cpp','SetSimGravity'),
  @('src\grenades\grenade_prediction.cpp','ARCTIC-GRENADE-FIX'),
  @('src\grenades\grenade_collision_mesh.cpp','MakeMeshProvider'),
  @('src\grenades\MapPhysics.cpp','AutoGameDir'),
  @('src\grenades\MapPhysics.cpp','MakeAutoProvider'),
  @('src\visuals\esp\EspOverlay.cpp','MakeAutoProvider')
)
foreach ($c in $checks) {
  $p = Join-Path $root $c[0]
  if (-not (Test-Path -LiteralPath $p)) { W ("[!!] missing " + $c[0]); continue }
  $n = 0
  foreach ($l in [System.IO.File]::ReadAllLines($p)) { if ($l.Contains($c[1])) { $n++ } }
  $tag = 'OK'
  if ($n -eq 0) { $tag = 'MISSING' }
  if ($n -gt 1) { $tag = 'DUPLICATE x' + $n }
  W ("[{0}] {1} :: {2} = {3}" -f $tag, $c[0], $c[1], $n)
}

if (-not $SkipBuild) {
  H 'build'
  $ms = (Get-Command msbuild -ErrorAction SilentlyContinue).Source
  if (-not $ms) {
    $found = Get-ChildItem 'C:\Program Files*\Microsoft Visual Studio\*\*\MSBuild\Current\Bin\MSBuild.exe' -ErrorAction SilentlyContinue |
             Sort-Object FullName -Descending | Select-Object -First 1
    if ($found) { $ms = $found.FullName }
  }
  if (-not $ms) { W '[!!] msbuild not found - run from a VS Developer prompt or add MSBuild to PATH' }
  else {
    W "msbuild: $ms"
    $log = & $ms (Join-Path $root 'Arctic-CS2.sln') /p:Configuration=Release /p:Platform=x64 /m 2>&1
    $errs = @()
    foreach ($l in $log) { if ($l -match ':\s+error\s+[A-Z]+\d+') { $errs += [string]$l } }
    foreach ($l in $log) { if ($l -match 'error LNK\d+') { $errs += [string]$l } }
    if ($errs.Count -eq 0) {
      $dll = Get-ChildItem -Path $root -Recurse -Filter '*.dll' -ErrorAction SilentlyContinue |
             Where-Object { $_.FullName -match '\\x64\\Release\\' -or $_.Name -like '*Arctic*' } |
             Sort-Object LastWriteTime -Descending | Select-Object -First 3
      W '[OK] no compile/link errors'
      foreach ($d in $dll) { W ("  dll: " + $d.FullName + "  " + $d.LastWriteTime) }
    } else {
      W ("[!!] {0} error line(s), first 12:" -f $errs.Count)
      $i = 0
      foreach ($e in $errs) { if ($i -ge 12) { break }; W ('  ' + $e.Trim()); $i++ }
    }
  }
} else { H 'build (skipped)' }

H 'steam libraries / map vpk'
$libs = New-Object System.Collections.Generic.List[string]
$steam = $null
foreach ($k in @('HKLM:\SOFTWARE\WOW6432Node\Valve\Steam','HKCU:\SOFTWARE\Valve\Steam')) {
  $v = (Get-ItemProperty -Path $k -Name InstallPath -ErrorAction SilentlyContinue).InstallPath
  if ($v) { $steam = $v; break }
}
if ($steam) {
  W "steam: $steam"
  [void]$libs.Add($steam)
  $vdf = Join-Path $steam 'steamapps\libraryfolders.vdf'
  if (Test-Path -LiteralPath $vdf) {
    foreach ($l in [System.IO.File]::ReadAllLines($vdf)) {
      if ($l -match '"path"\s+"([^"]+)"') { [void]$libs.Add(($Matches[1] -replace '\\\\','\')) }
    }
  }
} else { W '[!!] steam install path not in registry' }

$vpkCount = 0
foreach ($lib in $libs) {
  $maps = Join-Path $lib 'steamapps\common\Counter-Strike Global Offensive\game\csgo\maps'
  if (-not (Test-Path -LiteralPath $maps)) { W ("  no maps dir: " + $maps); continue }
  $vpks = Get-ChildItem -LiteralPath $maps -Filter '*.vpk' -ErrorAction SilentlyContinue
  W ("  " + $maps + " -> " + $vpks.Count + " vpk")
  $vpkCount += $vpks.Count
  foreach ($v in ($vpks | Select-Object -First 6)) { W ('    ' + $v.Name) }
}
if ($vpkCount -eq 0) { W '[!!] no map vpk found in any library - auto game dir will fail' }

H 'maps\*.obj (exact topology path)'
$objDir = Join-Path $root 'maps'
if (Test-Path -LiteralPath $objDir) {
  $objs = Get-ChildItem -LiteralPath $objDir -Filter '*.obj' -ErrorAction SilentlyContinue
  W ("  " + $objDir + " -> " + $objs.Count + " obj")
  foreach ($o in $objs) { W ("    " + $o.Name + "  " + [math]::Round($o.Length/1MB,2) + " MB") }
} else { W ("  no maps dir: " + $objDir) }

H 'live GSI map name'
$gsi = Join-Path $env:LOCALAPPDATA 'ArcticCS2\gsi-raw.json'
if (Test-Path -LiteralPath $gsi) {
  $fi = Get-Item -LiteralPath $gsi
  W ("  gsi-raw.json age: " + [math]::Round(((Get-Date) - $fi.LastWriteTime).TotalSeconds,1) + " s")
  try {
    $j = [System.IO.File]::ReadAllText($gsi) | ConvertFrom-Json
    $m = $j.map.name
    if ($m) { W ("  [OK] map.name = " + $m) } else { W '  [!!] map.name empty in gsi-raw.json' }
    W ("  provider=" + $j.provider.steamid + "  player.state=" + $j.player.state.health)
  } catch { W ('  [!!] gsi-raw.json parse failed: ' + $_.Exception.Message) }
} else { W ('  [!!] missing ' + $gsi + ' - GSI server never started') }

H 'physmesh.txt tail'
$pm = Join-Path $root 'physmesh.txt'
if (Test-Path -LiteralPath $pm) {
  $fi = Get-Item -LiteralPath $pm
  W ("  age: " + [math]::Round(((Get-Date) - $fi.LastWriteTime).TotalSeconds,1) + " s  size=" + $fi.Length)
  $tail = [System.IO.File]::ReadAllLines($pm)
  $from = [Math]::Max(0, $tail.Count - 14)
  for ($i = $from; $i -lt $tail.Count; $i++) { W ('  ' + $tail[$i]) }
} else { W '  [!!] physmesh.txt absent - mesh loader never ran' }

[System.IO.File]::WriteAllText($report, $sb.ToString(), (New-Object System.Text.UTF8Encoding($false)))
Write-Host ''
Write-Host ("report -> " + $report) -ForegroundColor Cyan
