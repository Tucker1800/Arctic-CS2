[CmdletBinding()]
param(
    [string]$Repo = 'C:\Users\Owner\Documents\Cheating\Arctic-CS2',
    [string]$Config = 'Beta',
    [string]$Injector = 'C:\Users\Owner\Downloads\Injector-x64\Injector-x64.exe',
    [switch]$SkipBuild,
    [int]$WatchSeconds = 45
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$dll = Join-Path $Repo "x64\$Config\ArcticCS2Internal-Beta.dll"
$log = Join-Path $Repo 'framediag.txt'

if (-not $SkipBuild) {
    $msbuild = 'C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe'
    $sln = Join-Path $Repo 'Arctic-CS2-Internal.sln'
    foreach ($p in @($msbuild, $sln)) { if (-not (Test-Path -LiteralPath $p)) { throw "missing: $p" } }
    Write-Host '=== build ===' -ForegroundColor Cyan
    & $msbuild $sln /m "/p:Configuration=$Config" /p:Platform=x64 /v:m /nologo 2>&1 | ForEach-Object {
        $l = "$_"
        if ($l -match ':\s*error\s+') { Write-Host $l -ForegroundColor Red }
        elseif ($l -match ':\s*warning\s+') { Write-Host $l -ForegroundColor Yellow }
        else { Write-Host $l }
    }
    if ($LASTEXITCODE -ne 0) { throw "build failed ($LASTEXITCODE)" }
    if (-not (Test-Path -LiteralPath $dll)) { throw 'DLL absent after build' }
}

$game = Get-Process cs2 -ErrorAction SilentlyContinue
if (-not $game) { throw 'cs2.exe not running - start it and reach the main menu' }
if (Test-Path -LiteralPath $log) { Move-Item -LiteralPath $log -Destination "$log.$(Get-Date -Format yyyyMMdd-HHmmss)" -Force }

Set-Clipboard -Value $dll
Write-Host "  clipboard <- $dll" -ForegroundColor Cyan
Write-Host '  injector: choose cs2.exe, Ctrl+V the DLL path' -ForegroundColor Cyan

$pid0 = $game.Id
Start-Process -FilePath $Injector | Out-Null
$deadline = (Get-Date).AddSeconds($WatchSeconds)
$verdict = 'watched to completion'
while ((Get-Date) -lt $deadline) {
    Start-Sleep -Milliseconds 500
    $p = Get-Process -Id $pid0 -ErrorAction SilentlyContinue
    if (-not $p) { $verdict = 'GAME EXITED'; break }
    if (-not $p.Responding) { $verdict = 'GAME FROZEN'; break }
}
Write-Host "`n$verdict" -ForegroundColor $(if ($verdict -eq 'watched to completion') { 'Green' } else { 'Red' })

if (-not (Test-Path -LiteralPath $log)) { Write-Host 'no framediag.txt - resolver never ran' -ForegroundColor Yellow; return }
Get-Content -LiteralPath $log -Tail 40

$anchorNew = [Convert]::ToUInt64('b628b0',16)
$anchorOld = [Convert]::ToUInt64('b6efe0',16)
$expected  = $anchorNew - (4 * ($anchorOld - $anchorNew))
Write-Host ("`nexpected@14201 ~0x{0:X}" -f $expected) -ForegroundColor DarkGray

$rows = @()
foreach ($line in Get-Content -LiteralPath $log) {
    if ($line -match '^cand=([0-9A-Fa-f]+)\s+dir=(-?\d+)\s+delta=[+-]([0-9A-Fa-f]+)\s+score=(\d+)') {
        $a = [Convert]::ToUInt64($Matches[1],16); $s = [int]$Matches[4]
        $rows += [pscustomobject]@{ Addr = $a; Score = $s; Dist = [Math]::Abs([double]$a - [double]$expected) }
    }
}
if ($rows) {
    $rows | Sort-Object @{E={$_.Score};Descending=$true}, Dist |
        Format-Table @{N='addr';E={'0x{0:X}' -f $_.Addr}}, Score, @{N='distFromExpected';E={'0x{0:X}' -f [int]$_.Dist}} -AutoSize |
        Out-String | Write-Host
    $rec = $rows | Where-Object { $_.Score -ge 3 -and $_.Dist -lt 0x8000 } | Sort-Object Dist | Select-Object -First 1
    if ($rec) { Write-Host ("RECOMMENDED 0x{0:X} (score {1})" -f $rec.Addr, $rec.Score) -ForegroundColor Green }
    else { Write-Host 'no strong candidate near expected' -ForegroundColor Yellow }
}
Get-Content -LiteralPath $log | Select-String -Pattern '^resolve:|^reentry|^sev' | ForEach-Object { Write-Host $_ -ForegroundColor Cyan }