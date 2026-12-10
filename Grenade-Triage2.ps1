param([switch]$SkipBuild)
$ErrorActionPreference = 'Continue'
$root = (Get-Location).Path
$report = Join-Path $root 'grenade-triage2.txt'
$sb = New-Object System.Text.StringBuilder
function Emit([string]$t) { Write-Host $t; [void]$sb.AppendLine($t) }
function Section([string]$t) { Emit ''; Emit ('=== ' + $t + ' ===') }

Section 'context'
Emit ('root: ' + $root)
Emit ('time: ' + (Get-Date -Format o))
Emit 'root listing:'
$top = @(Get-ChildItem -LiteralPath $root -File -ErrorAction SilentlyContinue | Sort-Object Name)
foreach ($f in ($top | Select-Object -First 40)) { Emit ('  ' + $f.Name + '  ' + $f.Length + 'b  ' + $f.LastWriteTime) }

Section 'project files (what MSBuild must actually open)'
$slns  = @(Get-ChildItem -Path $root -Recurse -File -Include *.sln -ErrorAction SilentlyContinue | Where-Object { $_.FullName -notmatch '\\x64\\|\\.git\\|\\third_party\\' })
$projs = @(Get-ChildItem -Path $root -Recurse -File -Include *.vcxproj -ErrorAction SilentlyContinue | Where-Object { $_.FullName -notmatch '\\x64\\|\\.git\\|\\third_party\\' })
Emit ("solutions: " + $slns.Count + "   projects: " + $projs.Count)
foreach ($s in $slns)  { Emit ('  SLN  ' + $s.FullName) }
foreach ($p in $projs) { Emit ('  PROJ ' + $p.FullName) }
if ($slns.Count -eq 0 -and $projs.Count -eq 0) { Emit '[!!] nothing buildable under the repo root' }
$buildTarget = $null
if ($slns.Count -gt 0) { $buildTarget = $slns[0].FullName }
elseif ($projs.Count -gt 0) { $buildTarget = $projs[0].FullName }

Section 'build artefacts (has the DLL ever been rebuilt?)'
$dlls = @(Get-ChildItem -Path $root -Recurse -File -Include *.dll -ErrorAction SilentlyContinue | Where-Object { $_.FullName -match '\\x64\\|\\Release\\|\\bin\\' })
if ($dlls.Count -eq 0) { Emit '[!!] no DLL under x64/Release/bin - in-tree build has never produced output' }
foreach ($d in ($dlls | Sort-Object LastWriteTime -Descending | Select-Object -First 6)) { Emit ('  ' + $d.FullName + '  ' + $d.LastWriteTime) }
$srcRoot = Join-Path $root 'src'
$newestSrc = $null
if (Test-Path -LiteralPath $srcRoot) {
  $newestSrc = Get-ChildItem -Path $srcRoot -Recurse -File -Include *.cpp,*.hpp,*.h -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 1
}
if ($newestSrc) { Emit ('  newest source: ' + $newestSrc.Name + '  ' + $newestSrc.LastWriteTime) }
if ($dlls.Count -gt 0 -and $newestSrc) {
  $newestDll = ($dlls | Sort-Object LastWriteTime -Descending | Select-Object -First 1)
  if ($newestDll.LastWriteTime -lt $newestSrc.LastWriteTime) { Emit '[!!] STALE: newest DLL predates newest source edit - the code was never rebuilt' }
  else { Emit '[OK] DLL newer than all sources' }
}

Section 'existing engine trace / map name API (needed to finish exact collision)'
$tracePat = 'TraceShape|TraceRay|IVEngineTrace|CTraceFilter|EngineTrace|GetLevelName|dwGlobalVars|mapname|CGlobalVars'
$hits = @()
if (Test-Path -LiteralPath $srcRoot) {
  $hits = @(Get-ChildItem -Path $srcRoot -Recurse -File -Include *.cpp,*.hpp,*.h -ErrorAction SilentlyContinue | Select-String -Pattern $tracePat -ErrorAction SilentlyContinue)
}
Emit ("hits: " + $hits.Count)
$shown = 0
foreach ($h in $hits) { if ($shown -ge 24) { break }; Emit ('  ' + $h.Path.Replace($root,'') + ':' + $h.LineNumber + '  ' + $h.Line.Trim()); $shown++ }
if ($hits.Count -eq 0) { Emit '  [!!] no trace wrapper anywhere in src' }

Section 'steam libraries'
$libs = New-Object System.Collections.Generic.List[string]
$steam = $null
foreach ($k in @('HKLM:\SOFTWARE\WOW6432Node\Valve\Steam','HKCU:\SOFTWARE\Valve\Steam')) {
  $v = (Get-ItemProperty -Path $k -Name InstallPath -ErrorAction SilentlyContinue).InstallPath
  if ($v) { $steam = $v; break }
}
if ($steam) {
  Emit ('steam: ' + $steam)
  [void]$libs.Add($steam)
  $vdf = Join-Path $steam 'steamapps\libraryfolders.vdf'
  if (Test-Path -LiteralPath $vdf) {
    foreach ($l in [System.IO.File]::ReadAllLines($vdf)) {
      if ($l -match '"path"\s+"([^"]+)"') { [void]$libs.Add(($Matches[1] -replace '\\\\','\')) }
    }
  }
} else { Emit '[!!] steam path not in registry' }

$mapsDir = $null
foreach ($lib in $libs) {
  $cand = Join-Path $lib 'steamapps\common\Counter-Strike Global Offensive\game\csgo\maps'
  if (Test-Path -LiteralPath $cand) { $mapsDir = $cand; Emit ('  maps dir: ' + $cand); break }
}
if (-not $mapsDir) { Emit '[!!] no CS2 maps dir found in any library' }

Section 'live map name vs actual map files'
$liveMap = ''
$gsiPath = Join-Path $env:LOCALAPPDATA 'ArcticCS2\gsi-raw.json'
if (Test-Path -LiteralPath $gsiPath) {
  $fi = Get-Item -LiteralPath $gsiPath
  $age = ((Get-Date) - $fi.LastWriteTime).TotalSeconds
  Emit ('  gsi-raw.json age: ' + [math]::Round($age,1) + ' s')
  if ($age -gt 60) { Emit '[!!] GSI STALE - the map name below may be from a previous session' }
  try {
    $j = [System.IO.File]::ReadAllText($gsiPath) | ConvertFrom-Json
    $liveMap = [string]$j.map.name
  } catch { Emit ('  [!!] gsi parse failed: ' + $_.Exception.Message) }
}
if ($liveMap) {
  Emit ('  live map.name: ' + $liveMap)
  if ($mapsDir) {
    $vpk = Join-Path $mapsDir ($liveMap + '.vpk')
    if (Test-Path -LiteralPath $vpk) { Emit ('  [OK] maps\' + $liveMap + '.vpk exists') }
    else { Emit ('  [!!] maps\' + $liveMap + '.vpk MISSING - workshop/custom map, PHYS lookup cannot succeed') }
  }
  foreach ($lib in $libs) {
    $ws = Join-Path $lib 'steamapps\workshop\content\730'
    if (Test-Path -LiteralPath $ws) {
      $found = @(Get-ChildItem -Path $ws -Recurse -File -Filter ($liveMap + '.vpk') -ErrorAction SilentlyContinue)
      if ($found.Count -gt 0) { foreach ($f in $found) { Emit ('  workshop vpk: ' + $f.FullName) } }
    }
  }
}

Section 'physmesh.txt triangle sanity (real maps need 200k+)'
$pm = Join-Path $root 'physmesh.txt'
if (Test-Path -LiteralPath $pm) {
  $fi = Get-Item -LiteralPath $pm
  Emit ('  age: ' + [math]::Round(((Get-Date) - $fi.LastWriteTime).TotalSeconds,1) + ' s  size=' + $fi.Length)
  $lines = [System.IO.File]::ReadAllLines($pm)
  $from = [Math]::Max(0, $lines.Count - 16)
  for ($i = $from; $i -lt $lines.Count; $i++) {
    $t = $lines[$i]
    if ($t -match 'tris=(\d+)') {
      $n = [int]$Matches[1]
      $verdict = '[!!] GARBAGE (< 20000)'
      if ($n -ge 20000) { $verdict = '[OK] plausible' }
      Emit ('  ' + $verdict + '  ' + $t.Trim())
    } else { Emit ('  ' + $t.Trim()) }
  }
} else { Emit '  [!!] physmesh.txt absent - mesh loader never ran' }

if (-not $SkipBuild) {
  Section 'build'
  if (-not $buildTarget) { Emit '[!!] no build target - skipping' }
  else {
    $ms = (Get-Command msbuild -ErrorAction SilentlyContinue).Source
    if (-not $ms) {
      $f = Get-ChildItem 'C:\Program Files*\Microsoft Visual Studio\*\*\MSBuild\Current\Bin\MSBuild.exe' -ErrorAction SilentlyContinue | Sort-Object FullName -Descending | Select-Object -First 1
      if ($f) { $ms = $f.FullName }
    }
    if (-not $ms) { Emit '[!!] msbuild not found' }
    else {
      Emit ('msbuild: ' + $ms)
      Emit ('target:  ' + $buildTarget)
      $log = & $ms $buildTarget /p:Configuration=Release /p:Platform=x64 /m 2>&1
      $errs = @()
      foreach ($l in $log) { if ([string]$l -match ' : error [A-Z]+[0-9]+') { $errs += [string]$l } }
      if ($errs.Count -eq 0) { Emit '[OK] build clean' }
      else {
        Emit ('[!!] ' + $errs.Count + ' error line(s), first 12:')
        $i = 0
        foreach ($e in $errs) { if ($i -ge 12) { break }; Emit ('  ' + $e.Trim()); $i++ }
      }
    }
  }
}

[System.IO.File]::WriteAllText($report, $sb.ToString(), (New-Object System.Text.UTF8Encoding($false)))
Write-Host ''
Write-Host ('report -> ' + $report) -ForegroundColor Cyan
