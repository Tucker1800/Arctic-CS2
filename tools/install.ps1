cd C:\Users\Owner\Documents\Cheating\arctic-loader
@'
#Requires -RunAsAdministrator
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$GameDir,
    [string]$Source = (Join-Path $PSScriptRoot 'payload'),
    [switch]$Driver
)
$ErrorActionPreference = 'Stop'

$GameDir = (Resolve-Path -LiteralPath $GameDir).Path
if (-not (Test-Path (Join-Path $GameDir 'cs2.exe'))) {
    throw "Not a CS2 bin\win64 directory: $GameDir"
}

$payload = (Resolve-Path -LiteralPath $Source).Path
$items = 'ArcticCS2Internal.dll', 'Runtime-Offsets.json', 'catalogue', 'Fonts', 'assets'
foreach ($name in $items) {
    if (-not (Test-Path -LiteralPath (Join-Path $payload $name))) {
        throw "Payload is incomplete, missing: $name"
    }
}

foreach ($name in $items) {
    $from = Join-Path $payload $name
    $to = Join-Path $GameDir $name
    if (Test-Path -LiteralPath $to) {
        $backup = "$to.bak"
        if (-not (Test-Path -LiteralPath $backup)) {
            Copy-Item -LiteralPath $to -Destination $backup -Recurse -Force
        }
    }
    Copy-Item -LiteralPath $from -Destination $to -Recurse -Force
    Write-Host "copied $name"
}

$root = Join-Path $PSScriptRoot 'trust\root.crt'
if (Test-Path -LiteralPath $root) {
    foreach ($store in 'Root', 'TrustedPublisher') {
        Import-Certificate -FilePath $root -CertStoreLocation "Cert:\LocalMachine\$store" | Out-Null
    }
    Write-Host 'trusted the Arctic root'
} else {
    Write-Warning 'trust\root.crt missing - the loader signature will not verify'
}

if ($Driver) {
    $sys = Join-Path $PSScriptRoot 'driver\ArcticMapper.sys'
    if (-not (Test-Path -LiteralPath $sys)) { throw 'driver\ArcticMapper.sys missing' }
    Copy-Item -LiteralPath $sys -Destination (Join-Path $env:SystemRoot 'System32\drivers\ArcticMapper.sys') -Force
    & sc.exe create ArcticMapper type= kernel start= demand binPath= (Join-Path $env:SystemRoot 'System32\drivers\ArcticMapper.sys') | Out-Null
    & sc.exe start ArcticMapper | Out-Null
    Write-Host 'driver installed and started'
}

Write-Host 'Done. Launch ArcticLoader.exe from this folder.'
'@ | Set-Content tools\install.ps1
Select-String -Path tools\install.ps1 -Pattern 'GameDir|Import-Certificate|sc.exe' | Select-Object LineNumber, Line