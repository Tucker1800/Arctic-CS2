$ErrorActionPreference = 'Continue'
$root = (Get-Location).Path
$report = Join-Path $root 'particle-api-probe.txt'
$sb = New-Object System.Text.StringBuilder

function Say([string]$t, [string]$c = 'Gray') {
    Write-Host $t -ForegroundColor $c
    [void]$sb.AppendLine($t)
}
function Section([string]$t) {
    Say ''
    Say ('=== ' + $t + ' ===') 'Cyan'
}

Section 'context'
Say ('root: ' + $root)
Say ('time: ' + (Get-Date -Format o))
if (-not (Test-Path (Join-Path $root 'src'))) {
    Say '[!!] src not found - run from the repo root' 'Red'
    [System.IO.File]::WriteAllText($report, $sb.ToString(), (New-Object System.Text.UTF8Encoding($false)))
    exit 1
}

$files = @(Get-ChildItem -Path (Join-Path $root 'src') -Recurse -File -Include *.cpp,*.hpp,*.h -ErrorAction SilentlyContinue)
Say ('source files scanned: ' + $files.Count)

Section 'signature / pattern resolver'
$pat = 'PATTERN\s*\(|patterns::|ScanPattern|FindPattern|Signature|ImageScan|sig::|pattern::|CreateInterface|vtable|VTable'
$hits = @($files | Select-String -Pattern $pat -ErrorAction SilentlyContinue)
Say ('hits: ' + $hits.Count)
$n = 0
foreach ($h in $hits) { if ($n -ge 30) { break }; Say ('  ' + $h.Path.Replace($root,'') + ':' + $h.LineNumber + '  ' + $h.Line.Trim()); $n++ }

Section 'existing particle / resource usage'
$pp = 'ParticleSystemMgr|particle_manager|particleSystem|CreateParticleEffect|SetControlPoint|SetEntityBinding|CBufferString|ResourceSystem|Precache'
$hits2 = @($files | Select-String -Pattern $pp -ErrorAction SilentlyContinue)
Say ('hits: ' + $hits2.Count)
$n = 0
foreach ($h in $hits2) { if ($n -ge 30) { break }; Say ('  ' + $h.Path.Replace($root,'') + ':' + $h.LineNumber + '  ' + $h.Line.Trim()); $n++ }

Section 'modules opened by the cheat'
$mf = @($files | Select-String -Pattern 'GetModuleHandle[WA]\s*\(\s*L?"(client|engine2|particles|schemasystem|tier0)' -ErrorAction SilentlyContinue)
Say ('hits: ' + $mf.Count)
foreach ($h in ($mf | Select-Object -First 20)) { Say ('  ' + $h.Path.Replace($root,'') + ':' + $h.LineNumber + '  ' + $h.Line.Trim()) }

Section 'offset snapshot lookup shape'
$of = @($files | Select-String -Pattern 'Global\s*\(\s*"|OptionalField\s*\(\s*"|->Global\(|->Field\(' -ErrorAction SilentlyContinue)
Say ('hits: ' + $of.Count)
$n = 0
foreach ($h in $of) { if ($n -ge 20) { break }; Say ('  ' + $h.Path.Replace($root,'') + ':' + $h.LineNumber + '  ' + $h.Line.Trim()); $n++ }

Section 'particle / resource globals found in data files'
$dataFiles = @(Get-ChildItem -Path $root -Recurse -File -Include *.json,*.txt -ErrorAction SilentlyContinue |
    Where-Object { $_.Name -match 'offset|schema|global|dump|netvar' -and $_.Length -lt 8MB } | Select-Object -First 8)
Say ('candidate files: ' + $dataFiles.Count)
foreach ($f in $dataFiles) {
    Say ('  file: ' + $f.FullName.Replace($root,''))
    $txt = [System.IO.File]::ReadAllText($f.FullName)
    foreach ($m in [regex]::Matches($txt, '"(dw[A-Za-z0-9_]{3,60})"')) {
        $name = $m.Groups[1].Value
        if ($name -match 'Particle|Resource|GameEntity|EntitySystem') { Say ('    ' + $name) 'Green' }
    }
}

Section 'particles.dll on disk'
foreach ($base in @('E:\SteamLibrary\steamapps\common\Counter-Strike Global Offensive\game\csgo', 'G:\Steam\steamapps\common\Counter-Strike Global Offensive\game\csgo')) {
    foreach ($name in @('particles.dll','client.dll','engine2.dll')) {
        $p = Join-Path $base ('bin\win64\' + $name)
        if (Test-Path -LiteralPath $p) { Say ('  ok  ' + $name + '  ' + $p) 'Green' }
    }
}

[System.IO.File]::WriteAllText($report, $sb.ToString(), (New-Object System.Text.UTF8Encoding($false)))
Write-Host ''
Write-Host ('report -> ' + $report) -ForegroundColor Cyan
