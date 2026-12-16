$ErrorActionPreference = 'Stop'
if (-not $PSScriptRoot) { $PSScriptRoot = Split-Path -Parent $MyInvocation.MyCommand.Path }
$script:Marker = 'ARCTIC-SPECTATOR'

function Get-RepoRoot {
    # PathInfo has .Path / .ProviderPath; .FullName does not exist on it.
    $d = (Get-Location).ProviderPath
    while ($d) {
        if (Test-Path (Join-Path $d 'src')) { return $d }
        $parent = Split-Path -Parent $d
        if (-not $parent -or $parent -eq $d) { break }
        $d = $parent
    }
    throw 'Run this from inside Arctic-CS2 (no src folder found above you).'
}

function Get-Path([string]$rel) { Join-Path (Get-RepoRoot) $rel }

function Read-Source([string]$rel) {
    $p = Get-Path $rel
    if (-not (Test-Path $p)) { throw "missing file: $rel" }
    [IO.File]::ReadAllText($p)
}

function Write-Source([string]$rel, [string]$text, [switch]$DryRun) {
    $p = Get-Path $rel
    if ($DryRun) { Write-Host ("[dry] would write {0} ({1} chars)" -f $rel, $text.Length) -ForegroundColor DarkYellow; return }
    [IO.File]::WriteAllText($p, $text, [Text.UTF8Encoding]::new($false))
    Write-Host ("[ok] wrote {0}" -f $rel) -ForegroundColor Green
}

function Get-Newline([string]$t) { if ($t -match "`r`n") { "`r`n" } else { "`n" } }
function Normalize-Newlines([string]$t) { ($t -replace "(`r`n|`n|`r)", "`r`n") }
function Get-Indent([string]$line) { ([regex]::Match($line, '^[ \t]*')).Value }

function Set-Backup([string]$rel) {
    $root = Get-RepoRoot
    $src  = Get-Path $rel
    if (-not (Test-Path $src)) { return }
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    $dest  = Join-Path $root ("_patch\_backup\$stamp\" + ($rel -replace '[\\/]', '__'))
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $dest) | Out-Null
    Copy-Item $src $dest -Force
    Write-Host ("[bak] {0}" -f $rel) -ForegroundColor DarkGray
}

# Insert $block after (or before) the first match of $anchor.
function Insert-At([string]$text, [string]$anchor, [string]$block, [switch]$Before, [switch]$DryRun) {
    if ($text.Contains("// $script:Marker")) { return @{ Text = $text; Changed = $false } }
    $m = [regex]::Match($text, $anchor)
    if (-not $m.Success) { throw "anchor not found: $anchor" }
    $nl = Get-Newline $text
    $pos = if ($Before) { $m.Index } else { $m.Index + $m.Length }
    # snap to whole line
    $lineStart = $text.LastIndexOf($nl, [Math]::Max(0, $pos - 1))
    if ($lineStart -lt 0) { $lineStart = 0 } else { $lineStart += $nl.Length }
    $indent = Get-Indent ($text.Substring($lineStart, [Math]::Min(80, $text.Length - $lineStart)))
    $lines = ($block -split "`r?`n") | ForEach-Object { if ($_.Length) { $indent + $_ } else { '' } }
    $insert = ($lines -join $nl) + $nl
    $at = if ($Before) { $lineStart } else { $pos + $nl.Length }
    @{ Text = $text.Insert($at, $insert); Changed = $true }
}

# Path.GetRelativePath is .NET Core only; 5.1 needs the Uri route.
function Get-RelPath([string]$fromDir, [string]$toPath) {
    $from = [IO.Path]::GetFullPath($fromDir).TrimEnd('\') + '\'
    $rel = ([Uri]$from).MakeRelativeUri([Uri]([IO.Path]::GetFullPath($toPath))).ToString()
    [Uri]::UnescapeDataString($rel) -replace '/', '\'
}
function Add-Include([string]$text, [string]$fromRel, [string]$headerRel, [switch]$DryRun) {
    if ($text -match [regex]::Escape((Split-Path -Leaf $headerRel))) { return @{ Text = $text; Changed = $false } }
    $nl = Get-Newline $text
    $fromDir = Split-Path -Parent (Get-Path $fromRel)
    $rel = (Get-RelPath $fromDir (Get-Path $headerRel)) -replace '\\', '/'
    $line = '#include "' + $rel + '"'
    $all = [regex]::Matches($text, '(?m)^[ \t]*#include[ \t]+[<"][^>"\r\n]+[>"]')
    if ($all.Count -eq 0) {
        return @{ Text = ($line + $nl + $text); Changed = $true }
    }
    $last = $all[$all.Count - 1]
    $at = $last.Index + $last.Length
    @{ Text = $text.Insert($at, $nl + $line); Changed = $true }
}
