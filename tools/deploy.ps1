param(
    [string]$Root = 'C:\Users\Owner\Documents\Cheating\Arctic-CS2',
    [string]$Loader = 'C:\Users\Owner\Documents\Cheating\Arctic-Loader',
    [string]$Injector = 'C:\Users\Owner\Downloads\Injector-x64\Injector-x64.exe',
    [string]$Config = 'Beta',
    [switch]$SkipShip, [switch]$NoInject
)
$ErrorActionPreference = 'Stop'
$dll = Join-Path $Root "x64\$Config\ArcticCS2Internal-$Config.dll"
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path $vswhere)) { throw 'vswhere missing - VS Build Tools not installed' }
$msbuild = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
if (-not $msbuild) { throw 'MSBuild not found' }
'[1/5] build'
& $msbuild (Join-Path $Root 'Arctic-CS2-Internal.sln') /m "/p:Configuration=$Config" /p:Platform=x64 /v:m /nologo
if ($LASTEXITCODE -ne 0) { throw "build failed: $LASTEXITCODE" }
if (-not (Test-Path $dll)) { throw "no dll at $dll" }
(Get-Item $dll).LastWriteTime = Get-Date
if (-not $SkipShip) {
    '[2/5] ship'
    Push-Location (Join-Path $Loader 'tools')
    try { & (Join-Path $Loader 'tools\ship2.ps1') } finally { Pop-Location }
    if ($LASTEXITCODE -ne 0) { throw "ship failed: $LASTEXITCODE" }
} else { '[2/5] ship skipped' }
'[3/5] stage'
Copy-Item (Join-Path $Loader 'dist\payload\ArcticCS2Internal.dll') (Join-Path $Loader "dist\payload\CS2-Internal-$Config.dll") -Force
if ($NoInject) { '[4/5] inject skipped'; return }
'[4/5] inject'
$out = & $Injector $dll cs2.exe 2>&1
$out
if ($LASTEXITCODE -ne 0) { throw "inject failed: $LASTEXITCODE" }
'[5/5] base'
$m = [regex]::Match(($out -join "`n"), 'Mapped DLL at ([0-9A-Fa-f]+)')
if (-not $m.Success) { throw 'no base in injector output' }
$base = '0x' + $m.Groups[1].Value.ToUpper()
New-Item -ItemType Directory -Force (Join-Path $Root 'work') | Out-Null
Set-Content (Join-Path $Root 'work\last-base.txt') $base
"base $base  (pid $((Get-Process cs2).Id))"
