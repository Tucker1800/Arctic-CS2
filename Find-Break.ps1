#Requires -Version 5.1
<#
.SYNOPSIS
    Finds structural damage in a source tree: duplicated declarations,
    includes inside a scope, balanced braces, ${1} artifacts, mixed line
    endings, and the D3D11/ImGui include order per file.

.DESCRIPTION
    Report only. Nothing is written.
#>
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
Write-Host "Root: $Root`n"

$files = Get-ChildItem -Path (Join-Path $Root 'src') -Recurse -Include *.cpp, *.hpp, *.h -File |
         Where-Object { $_.FullName -notmatch '\\third_party\\' }

function Read-File([string]$p) {
    return (New-Object System.Text.UTF8Encoding($false, $false)).GetString([System.IO.File]::ReadAllBytes($p))
}

# ------------------------------------------------------------------ balance
Write-Host "=== brace / paren balance (non-zero is damage) ===" -ForegroundColor Cyan
foreach ($f in $files) {
    $t = Read-File $f.FullName
    # strip line comments and block comments and string literals roughly
    $t = [regex]::Replace($t, '/\*.*?\*/', '', 'Singleline')
    $t = [regex]::Replace($t, '//[^\n]*', '')
    $t = [regex]::Replace($t, '"(?:\\.|[^"\\])*"', '""')
    $t = [regex]::Replace($t, "'(?:\\.|[^'\\])*'", "''")
    $ob = ([regex]::Matches($t, '\{')).Count; $cb = ([regex]::Matches($t, '\}')).Count
    $op = ([regex]::Matches($t, '\(')).Count; $cp = ([regex]::Matches($t, '\)')).Count
    if ($ob -ne $cb -or $op -ne $cp) {
        $rel = $f.FullName.Substring($Root.Length).TrimStart('\')
        Write-Host ("  {0}  braces {1}/{2}  parens {3}/{4}" -f $rel, $ob, $cb, $op, $cp) -ForegroundColor Yellow
    }
}

# ---------------------------------------------------- suspicious includes
Write-Host "`n=== indented includes (inside a scope) ===" -ForegroundColor Cyan
$found = $false
foreach ($f in $files) {
    $t = Read-File $f.FullName
    $lines = $t -split "`n"
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -match '^[ \t]+#\s*include') {
            $rel = $f.FullName.Substring($Root.Length).TrimStart('\')
            Write-Host ("  {0}:{1}: {2}" -f $rel, ($i + 1), $lines[$i].Trim()) -ForegroundColor Yellow
            $found = $true
        }
    }
}
if (-not $found) { Write-Host "  none" -ForegroundColor Green }

Write-Host "`n=== .cpp included from another file ===" -ForegroundColor Cyan
$found = $false
foreach ($f in $files) {
    $t = Read-File $f.FullName
    foreach ($m in [regex]::Matches($t, '#\s*include\s+"[^"]*\.(?:cpp|cc|cxx)"')) {
        $rel = $f.FullName.Substring($Root.Length).TrimStart('\')
        $ln = ($t.Substring(0, $m.Index) -split "`n").Count
        Write-Host ("  {0}:{1}: {2}" -f $rel, $ln, $m.Value) -ForegroundColor Yellow
        $found = $true
    }
}
if (-not $found) { Write-Host "  none" -ForegroundColor Green }

# ------------------------------------------------- duplicated declarations
Write-Host "`n=== declaration census for the redeclared globals ===" -ForegroundColor Cyan
$names = @('device', 'context', 'target', 'menuVisible', 'texturesReady', 'activeChain')
foreach ($n in $names) {
    $rx = [regex]::new("\b$n\b\s*(?:=|;|\{|\(|\[)")
    $hits = @()
    foreach ($f in $files) {
        $t = Read-File $f.FullName
        $lines = $t -split "`n"
        for ($i = 0; $i -lt $lines.Count; $i++) {
            if ($rx.IsMatch($lines[$i])) {
                $rel = $f.FullName.Substring($Root.Length).TrimStart('\')
                $hits += ("{0}:{1}: {2}" -f $rel, ($i + 1), $lines[$i].Trim())
            }
        }
    }
    if ($hits.Count -gt 1) {
        Write-Host ("  {0} ({1} hits)" -f $n, $hits.Count) -ForegroundColor Yellow
        $hits | Select-Object -First 8 | ForEach-Object { Write-Host ("    {0}" -f $_) }
    }
}

# --------------------------------------------------- artifact / byte damage
Write-Host "`n=== artifacts ===" -ForegroundColor Cyan
foreach ($f in $files) {
    $t = Read-File $f.FullName
    $rel = $f.FullName.Substring($Root.Length).TrimStart('\')
    if ($t.Contains('${1}')) { Write-Host ("  {0}: literal `${{1}}" -f $rel) -ForegroundColor Yellow }
    if ($t.Contains([string][char]0x00EF + [string][char]0x00BB + [string][char]0x00BF)) {
        Write-Host ("  {0}: mangled BOM" -f $rel) -ForegroundColor Yellow }
    if ($t.Contains('<<<<<<<') -or $t.Contains('>>>>>>>')) {
        Write-Host ("  {0}: merge marker" -f $rel) -ForegroundColor Yellow }
    $crlf = ([regex]::Matches($t, "`r`n")).Count
    $lone = ([regex]::Matches($t, "(?<!`r)`n")).Count
    if ($crlf -gt 0 -and $lone -gt 0) { Write-Host ("  {0}: mixed line endings ({1} CRLF, {2} LF)" -f $rel, $crlf, $lone) -ForegroundColor Yellow }
}

# -------------------------------------------------------- D3D11 include order
Write-Host "`n=== D3D11 / ImGui include order ===" -ForegroundColor Cyan
$needles = @('#include <d3d11.h>', '#include <dxgi.h>', '#include <wrl/client.h>', 'imgui_impl_dx11.h')
foreach ($f in $files) {
    $t = Read-File $f.FullName
    $lines = $t -split "`n"
    $hits = @()
    for ($i = 0; $i -lt $lines.Count; $i++) {
        foreach ($n in $needles) {
            if ($lines[$i].Contains($n)) { $hits += ("L{0} {1}" -f ($i + 1), $n) }
        }
    }
    if ($hits.Count -eq 0) { continue }
    $rel = $f.FullName.Substring($Root.Length).TrimStart('\')
    Write-Host ("  {0}" -f $rel) -ForegroundColor Green
    $hits | ForEach-Object { Write-Host ("    {0}" -f $_) }
}

# ------------------------------------------------------------ API arity
Write-Host "`n=== ImGui_ImplDX11_Init / GetDevice call sites ===" -ForegroundColor Cyan
foreach ($f in $files) {
    $t = Read-File $f.FullName
    $lines = $t -split "`n"
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -match 'ImGui_ImplDX11_Init\s*\(' -or $lines[$i] -match '->GetDevice\s*\(') {
            $rel = $f.FullName.Substring($Root.Length).TrimStart('\')
            Write-Host ("  {0}:{1}: {2}" -f $rel, ($i + 1), $lines[$i].Trim())
        }
    }
}
