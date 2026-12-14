param(
    [string]$GameCsgo = '',
    [string]$Filter = 'soul|death|fade|ghost|spirit|dissolve|ascend|vanish|smoke'
)
$ErrorActionPreference = 'Stop'

function Find-Csgo {
    if ($GameCsgo -and (Test-Path -LiteralPath $GameCsgo)) { return $GameCsgo }
    $libs = @()
    foreach ($k in @('HKLM:\SOFTWARE\WOW6432Node\Valve\Steam','HKCU:\SOFTWARE\Valve\Steam')) {
        $v = (Get-ItemProperty -Path $k -Name InstallPath -ErrorAction SilentlyContinue).InstallPath
        if ($v) { $libs += $v; break }
    }
    foreach ($lib in @($libs)) {
        $vdf = Join-Path $lib 'steamapps\libraryfolders.vdf'
        if (Test-Path -LiteralPath $vdf) {
            foreach ($l in [System.IO.File]::ReadAllLines($vdf)) {
                if ($l -match '"path"\s+"([^"]+)"') { $libs += ($Matches[1] -replace '\\\\','\') }
            }
        }
    }
    $libs += 'E:\SteamLibrary'
    foreach ($lib in ($libs | Select-Object -Unique)) {
        $c = Join-Path $lib 'steamapps\common\Counter-Strike Global Offensive\game\csgo'
        if (Test-Path -LiteralPath (Join-Path $c 'pak01_dir.vpk')) { return $c }
    }
    return ''
}

$csgo = Find-Csgo
if (-not $csgo) { Write-Host '[!!] csgo not found - pass -GameCsgo "X:\...\game\csgo"' -ForegroundColor Red; return }
$vpk = Join-Path $csgo 'pak01_dir.vpk'
Write-Host ("vpk: " + $vpk)

$b = [System.IO.File]::ReadAllBytes($vpk)
if ($b.Length -lt 28) { Write-Host '[!!] vpk too small' -ForegroundColor Red; return }
$sig  = [BitConverter]::ToUInt32($b, 0)
$ver  = [BitConverter]::ToUInt32($b, 4)
$tree = [BitConverter]::ToUInt32($b, 8)
if ($sig -ne 0x55AA1234) { Write-Host '[!!] not a vpk' -ForegroundColor Red; return }
$end = [Math]::Min($b.Length, 28 + [int]$tree)
Write-Host ("version " + $ver + "  tree=" + $tree + "  bytes=" + $b.Length)

$i = 28
$count = 0
$hits = New-Object System.Collections.Generic.List[string]

while ($i -lt $end) {
    $s = $i; while ($i -lt $end -and $b[$i] -ne 0) { $i++ }
    if ($i -eq $s) { break }
    $ext = [Text.Encoding]::ASCII.GetString($b, $s, $i - $s); $i++

    while ($i -lt $end) {
        $s = $i; while ($i -lt $end -and $b[$i] -ne 0) { $i++ }
        if ($i -eq $s) { $i++; break }
        $dir = [Text.Encoding]::ASCII.GetString($b, $s, $i - $s); $i++

        while ($i -lt $end) {
            $s = $i; while ($i -lt $end -and $b[$i] -ne 0) { $i++ }
            if ($i -eq $s) { $i++; break }
            $name = [Text.Encoding]::ASCII.GetString($b, $s, $i - $s); $i++
            if ($i + 18 -gt $b.Length) { break }
            $preload = [BitConverter]::ToUInt16($b, $i + 4)
            $i += 18 + $preload
            $count++
            $full = "$dir/$name.$ext"
            if ($full -like 'particles/*' -and $full -match $Filter) { [void]$hits.Add($full) }
        }
    }
}

Write-Host ("entries walked: " + $count)
Write-Host ("matches: " + $hits.Count) -ForegroundColor Cyan
foreach ($h in ($hits | Sort-Object -Unique)) { Write-Host ('  ' + $h) }
