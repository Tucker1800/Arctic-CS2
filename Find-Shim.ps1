#Requires -Version 5.1
<#
.SYNOPSIS
    Locates the DLL shim entry file and reports its structural state.

.DESCRIPTION
    Searches every .cpp outside third_party for the shim's own symbols, then for
    each match reports:
      * path, line count, newline style
      * literal-aware brace and paren balance (comments, strings, char literals
        and raw strings R"d( )d" are stripped first)
      * whether the markers that matter are present
      * the first three and last six lines, so truncation is visible

    Nothing is written. Run it before and after replacing the file.

.PARAMETER Root
    Project folder. Defaults to the script's own folder, then the current dir.

.PARAMETER Dump
    Also print the last 30 lines of every match.

.EXAMPLE
    .\Find-Shim.ps1
    .\Find-Shim.ps1 -Dump
#>
[CmdletBinding()]
param(
    [string]$Root = '',
    [switch]$Dump
)

$ErrorActionPreference = 'Stop'

if ([string]::IsNullOrWhiteSpace($Root)) {
    if (-not [string]::IsNullOrWhiteSpace($PSScriptRoot)) {
        $Root = $PSScriptRoot
    } elseif (-not [string]::IsNullOrWhiteSpace($MyInvocation.MyCommand.Path)) {
        $Root = Split-Path -Path $MyInvocation.MyCommand.Path -Parent
    } else {
        $Root = (Get-Location).Path
    }
}
$Root = (Resolve-Path -Path $Root).Path.TrimEnd('\', '/')
Write-Host "Root: $Root`n"

function Read-Any([string]$p) {
    return (New-Object System.Text.UTF8Encoding($false, $false)).GetString(
        [System.IO.File]::ReadAllBytes($p))
}

# Literal-aware scan: strips comments, string literals, char literals and raw
# strings before counting, and records depth per line.
function Measure-Balance([string]$text) {
    $lines   = $text -split "`n"
    $depth   = 0
    $paren   = 0
    $negAt   = -1
    $state   = 'normal'
    $rawDelim = ''
    $depthAll = New-Object System.Collections.Generic.List[int]

    for ($li = 0; $li -lt $lines.Count; $li++) {
        $line = $lines[$li]
        $i = 0
        while ($i -lt $line.Length) {
            $c = $line[$i]
            $n = if ($i + 1 -lt $line.Length) { $line[$i + 1] } else { [char]0 }

            if ($state -eq 'line') { break }
            if ($state -eq 'block') {
                if ($c -eq '*' -and $n -eq '/') { $state = 'normal'; $i += 2; continue }
                $i++; continue
            }
            if ($state -eq 'string') {
                if ($c -eq '\') { $i += 2; continue }
                if ($c -eq '"') { $state = 'normal' }
                $i++; continue
            }
            if ($state -eq 'char') {
                if ($c -eq '\') { $i += 2; continue }
                if ($c -eq [char]"'") { $state = 'normal' }
                $i++; continue
            }
            if ($state -eq 'raw') {
                if ($c -eq ')') {
                    $want = $rawDelim + [string][char]'"'
                    if (($i + 1 + $want.Length) -le $line.Length -and
                        $line.Substring($i + 1, $want.Length) -eq $want) {
                        $state = 'normal'; $i += 1 + $want.Length; continue
                    }
                }
                $i++; continue
            }

            if ($c -eq '/' -and $n -eq '/') { $state = 'line'; break }
            if ($c -eq '/' -and $n -eq '*') { $state = 'block'; $i += 2; continue }
            if ($c -eq 'R' -and $n -eq '"') {
                $j = $i + 2; $delim = ''
                while ($j -lt $line.Length -and $line[$j] -ne '(' -and $line[$j] -ne '"') {
                    $delim += $line[$j]; $j++
                }
                if ($j -lt $line.Length -and $line[$j] -eq '(') {
                    $state = 'raw'; $rawDelim = $delim; $i = $j + 1; continue
                }
            }
            if ($c -eq '"') { $state = 'string'; $i++; continue }
            if ($c -eq [char]"'") { $state = 'char'; $i++; continue }

            if ($c -eq '{') { $depth++ }
            elseif ($c -eq '}') {
                $depth--
                if ($depth -lt 0 -and $negAt -lt 0) { $negAt = $li + 1 }
            }
            elseif ($c -eq '(') { $paren++ }
            elseif ($c -eq ')') { $paren-- }
            $i++
        }
        if ($state -eq 'line') { $state = 'normal' }
        $depthAll.Add($depth)
    }

    [pscustomobject]@{
        Depth    = $depth
        Paren    = $paren
        NegAt    = $negAt
        Lines    = $lines
        DepthAll = $depthAll
    }
}

$markers = @(
    'RunArcticInternal'
    'OverlayThread'
    'ArcticStop'
    'ArcticWaitIdle'
    'ArcticInit'
    'ArcticEntry'
    'CacheImageHeaderValues'
)

$candidates = Get-ChildItem -Path (Join-Path $Root 'src') -Recurse -Include *.cpp -File |
              Where-Object { $_.FullName -notmatch '\\third_party\\' } |
              Sort-Object FullName

if ($candidates.Count -eq 0) {
    Write-Host "No .cpp under $Root\src" -ForegroundColor Yellow
    return
}

$matches = New-Object System.Collections.Generic.List[object]
foreach ($f in $candidates) {
    $t = Read-Any $f.FullName
    $hits = @()
    foreach ($m in $markers) { if ($t.Contains($m)) { $hits += $m } }
    # require the shim's own entry symbols, not just a mention
    if ($t.Contains('ArcticWaitIdle') -or $t.Contains('RunArcticInternal')) {
        $matches.Add([pscustomobject]@{ File = $f; Text = $t; Hits = ($hits -join ', ') })
    }
}

if ($matches.Count -eq 0) {
    Write-Host "No shim entry file found. Every .cpp with a line count, newest first:" -ForegroundColor Yellow
    $candidates | Sort-Object LastWriteTime -Descending | ForEach-Object {
        $t = Read-Any $_.FullName
        Write-Host ("  {0,-58} {1,6} lines  {2}" -f
            $_.FullName.Substring($Root.Length).TrimStart('\'),
            (($t -split "`n").Count), $_.LastWriteTime.ToString('MM-dd HH:mm'))
    }
    return
}

foreach ($m in $matches) {
    $rel   = $m.File.FullName.Substring($Root.Length).TrimStart('\')
    $text  = $m.Text
    $crlf  = ([regex]::Matches($text, "`r`n")).Count
    $lf    = ([regex]::Matches($text, "(?<!`r)`n")).Count
    $style = if ($crlf -gt 0 -and $lf -gt 0) { "mixed ($crlf CRLF, $lf LF)" }
             elseif ($crlf -gt 0) { 'CRLF' } else { 'LF' }

    Write-Host ("`n=== {0} ===" -f $rel) -ForegroundColor Cyan
    Write-Host ("  lines: {0}   newlines: {1}   bytes: {2}" -f
        (($text -split "`n").Count), $style, $m.File.Length)

    $bal = Measure-Balance $text
    $ok  = ($bal.Depth -eq 0 -and $bal.Paren -eq 0)
    $colour = if ($ok) { 'Green' } else { 'Red' }
    Write-Host ("  braces: {0}   parens: {1}" -f $bal.Depth, $bal.Paren) -ForegroundColor $colour

    if ($bal.NegAt -gt 0) {
        Write-Host ("  EXTRA '}}' at line {0}" -f $bal.NegAt) -ForegroundColor Red
        $from = [Math]::Max(0, $bal.NegAt - 4)
        $to   = [Math]::Min($bal.Lines.Count - 1, $bal.NegAt + 2)
        for ($k = $from; $k -le $to; $k++) {
            $mark = if ($k -eq $bal.NegAt - 1) { '>>' } else { '  ' }
            Write-Host ("  {0} {1,5} d={2,3} | {3}" -f $mark, ($k + 1), $bal.DepthAll[$k], $bal.Lines[$k])
        }
    }
    if ($bal.Depth -gt 0) {
        Write-Host ("  {0} unclosed block(s) - last depth-0 line is where it starts" -f $bal.Depth) -ForegroundColor Red
    }

    Write-Host "  markers:"
    foreach ($needle in @(
        'ArcticWaitIdle'
        'ArcticStop'
        'ArcticInit'
        'ArcticDetach'
        'ArcticEntry'
        'RunArcticInternal'
        'OverlayThread'
        'CacheImageHeaderValues'
        'gEntryPoint'
        'gImageSize'
    )) {
        $present = $text.Contains($needle)
        $count   = ([regex]::Matches($text, [regex]::Escape($needle))).Count
        $flag    = if ($present) { '[x]' } else { '[ ]' }
        Write-Host ("    {0} {1,-26} {2}" -f $flag, $needle, $count)
    }

    # The specific damage from the broken paste: ArcticEntry defined but never
    # reached, because DllMain never closed.
    $dllMainClosed = ($text -match 'return TRUE;\s*\}\s*(//\s*-+\s*kernel map entry|static BOOL ArcticEntry)')
    Write-Host ("    {0} DllMain closed before ArcticEntry" -f
        $(if ($dllMainClosed) { '[x]' } else { '[ ]' })) -ForegroundColor $(if ($dllMainClosed) { 'Green' } else { 'Red' })

    $lines = $text -split "`n"
    Write-Host "  first 3:"
    for ($i = 0; $i -lt [Math]::Min(3, $lines.Count); $i++) {
        Write-Host ("    {0,4}: {1}" -f ($i + 1), $lines[$i].TrimEnd())
    }
    Write-Host "  last 6:"
    $start = [Math]::Max(0, $lines.Count - 6)
    for ($i = $start; $i -lt $lines.Count; $i++) {
        Write-Host ("    {0,4}: {1}" -f ($i + 1), $lines[$i].TrimEnd())
    }

    if ($Dump) {
        Write-Host "  last 30:"
        $start = [Math]::Max(0, $lines.Count - 30)
        for ($i = $start; $i -lt $lines.Count; $i++) {
            Write-Host ("    {0,4}: {1}" -f ($i + 1), $lines[$i].TrimEnd())
        }
    }
}

Write-Host "`nLegend: braces/parens must both be 0. A '[ ]' on 'DllMain closed' means the"
Write-Host "attach path is missing 'return TRUE;' and its closing brace, which is what"
Write-Host "made ArcticEntry parse inside DllMain."
