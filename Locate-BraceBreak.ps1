#Requires -Version 5.1
<#
.SYNOPSIS
    Locates the line where brace/paren nesting breaks, and diffs against the
    newest sibling backup.

.DESCRIPTION
    An extra '}' closes a function early, so the rest of its body is parsed at
    namespace scope. Statements then become declarations, which produces
    errors like "'->': trailing return type is not allowed" and
    "X: redefinition; different basic types" for every global the body used.

    Comments, string literals, char literals and raw strings R"d(...)d" are
    stripped before counting, so brace characters inside literals do not
    create false positives.

    Reports:
      * depth and paren balance at EOF
      * the first line where depth goes negative (the extra '}')
      * the last depth-0 line followed by an unclosed block (a missing '}')
      * a side-by-side diff against the newest sibling backup

.PARAMETER File
    Source-relative path, e.g. src/runtime/InternalRuntime.cpp

.PARAMETER Context
    Lines of context around the reported line.

.EXAMPLE
    .\Locate-BraceBreak.ps1 -File src/runtime/InternalRuntime.cpp
    .\Locate-BraceBreak.ps1 -File src/menu/Base_Menu.cpp -Context 8
#>
[CmdletBinding()]
param(
    [string]$Root = '',
    [string]$File = 'src/runtime/InternalRuntime.cpp',
    [int]$Context = 5,
    [switch]$NoDiff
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
$path = Join-Path -Path $Root -ChildPath $File
if (-not (Test-Path -LiteralPath $path)) { throw "missing $File under $Root" }

function Read-Any([string]$p) {
    return (New-Object System.Text.UTF8Encoding($false, $false)).GetString(
        [System.IO.File]::ReadAllBytes($p))
}

$raw     = Read-Any $path
$isCrlf  = $raw.Contains("`r`n")
$lines   = $raw.Replace("`r`n", "`n") -split "`n"

Write-Host ("{0}" -f $File)
Write-Host ("  lines={0}  newlines={1}" -f $lines.Count, $(if ($isCrlf) { "CRLF" } else { "LF" }))

# ---------------------------------------------------------------------------
# state machine: strip literals/comments, track depth per line
# ---------------------------------------------------------------------------
$depth      = 0
$paren      = 0
$state      = "normal"
$rawDelim   = ""
$negAt      = -1
$negParenAt = -1
$depthAfter = [int[]]::new($lines.Count)
$zones      = New-Object System.Collections.Generic.List[int]

for ($li = 0; $li -lt $lines.Count; $li++) {
    $line = $lines[$li]
    $i = 0
    while ($i -lt $line.Length) {
        $c = $line[$i]
        $n = if ($i + 1 -lt $line.Length) { $line[$i + 1] } else { [char]0 }

        if ($state -eq "line") { break }

        if ($state -eq "block") {
            if ($c -eq [char]'*' -and $n -eq [char]'/') { $state = "normal"; $i += 2; continue }
            $i++; continue
        }
        if ($state -eq "string") {
            if ($c -eq [char]'\') { $i += 2; continue }
            if ($c -eq [char]'"')  { $state = "normal" }
            $i++; continue
        }
        if ($state -eq "char") {
            if ($c -eq [char]'\') { $i += 2; continue }
            if ($c -eq [char]"'")  { $state = "normal" }
            $i++; continue
        }
        if ($state -eq "raw") {
            if ($c -eq [char]')') {
                $want = $rawDelim + [string][char]'"'
                if (($i + 1 + $want.Length) -le $line.Length) {
                    if ($line.Substring($i + 1, $want.Length) -eq $want) {
                        $state = "normal"
                        $i += 1 + $want.Length
                        continue
                    }
                }
            }
            $i++; continue
        }

        # normal
        if ($c -eq [char]'/' -and $n -eq [char]'/') { $state = "line"; break }
        if ($c -eq [char]'/' -and $n -eq [char]'*') { $state = "block"; $i += 2; continue }
        if ($c -eq [char]'R' -and $n -eq [char]'"') {
            $j = $i + 2
            $delim = ""
            while ($j -lt $line.Length -and $line[$j] -ne [char]'(' -and $line[$j] -ne [char]'"') {
                $delim += $line[$j]
                $j++
            }
            if ($j -lt $line.Length -and $line[$j] -eq [char]'(') {
                $state = "raw"
                $rawDelim = $delim
                $i = $j + 1
                continue
            }
        }
        if ($c -eq [char]'"')  { $state = "string"; $i++; continue }
        if ($c -eq [char]"'")  { $state = "char";   $i++; continue }

        if ($c -eq [char]'{') {
            $depth++
        } elseif ($c -eq [char]'}') {
            $depth--
            if ($depth -lt 0 -and $negAt -lt 0) { $negAt = $li + 1 }
        } elseif ($c -eq [char]'(') {
            $paren++
        } elseif ($c -eq [char]')') {
            $paren--
            if ($paren -lt 0 -and $negParenAt -lt 0) { $negParenAt = $li + 1 }
        }
        $i++
    }
    if ($state -eq "line") { $state = "normal" }
    $depthAfter[$li] = $depth
    if ($depth -eq 0) { $zones.Add($li + 1) }
}

Write-Host ("  final depth={0}  final paren={1}   (0 and 0 = balanced)" -f $depth, $paren) `
    -ForegroundColor $(if ($depth -eq 0 -and $paren -eq 0) { "Green" } else { "Yellow" })

function Show-Context {
    param([int]$LineNo, [string]$Why)
    if ($LineNo -le 0) { return }
    Write-Host ""
    Write-Host ("  {0} at L{1}" -f $Why, $LineNo) -ForegroundColor Yellow
    $from = [Math]::Max(0, $LineNo - 1 - $Context)
    $to   = [Math]::Min($lines.Count - 1, $LineNo - 1 + $Context)
    for ($k = $from; $k -le $to; $k++) {
        $mark = "  "
        if ($k -eq ($LineNo - 1)) { $mark = ">>" }
        Write-Host ("  {0} {1,5} d={2,3} | {3}" -f $mark, ($k + 1), $depthAfter[$k], $lines[$k])
    }
}

# ---------------------------------------------------------------------------
# report
# ---------------------------------------------------------------------------
if ($negAt -gt 0) {
    Show-Context $negAt "extra '}' (depth went negative)"
} elseif ($depth -gt 0) {
    if ($zones.Count -gt 0) {
        $lastZero = $zones[$zones.Count - 1]
        if ($lastZero -lt $lines.Count) {
            Show-Context ($lastZero + 1) ("unclosed block starts here, missing {0} '}}'" -f $depth)
        } else {
            Write-Host ("`n  depth {0} left open at EOF" -f $depth) -ForegroundColor Yellow
        }
    } else {
        Write-Host "`n  depth never returns to 0: the first block is unclosed" -ForegroundColor Yellow
        Show-Context 1 "first block"
    }
} elseif ($paren -ne 0) {
    if ($negParenAt -gt 0) {
        Show-Context $negParenAt "extra ')'"
    } else {
        Write-Host ("`n  paren imbalance of {0}: unclosed '(' somewhere" -f $paren) -ForegroundColor Yellow
    }
} else {
    Write-Host "  balanced" -ForegroundColor Green
}

# ---------------------------------------------------------------------------
# diff against the newest backup
# ---------------------------------------------------------------------------
if (-not $NoDiff) {
    $dir  = Split-Path -Path $path -Parent
    $base = Split-Path -Path $path -Leaf
    $backs = @(Get-ChildItem -LiteralPath $dir -File |
               Where-Object { $_.Name -like ($base + ".*") } |
               Sort-Object LastWriteTime -Descending)

    if ($backs.Count -eq 0) {
        Write-Host "`n  no sibling backups found" -ForegroundColor DarkGray
    } else {
        $use = $backs[0]
        Write-Host ""
        Write-Host ("  diff vs {0}  ({1})" -f $use.Name, $use.LastWriteTime.ToString("HH:mm:ss")) -ForegroundColor Cyan
        $old = (Read-Any $use.FullName).Replace("`r`n", "`n") -split "`n"
        $max = [Math]::Max($old.Count, $lines.Count)
        $shown = 0
        for ($k = 0; $k -lt $max -and $shown -lt 40; $k++) {
            $a = if ($k -lt $old.Count)  { $old[$k] }   else { $null }
            $b = if ($k -lt $lines.Count){ $lines[$k] } else { $null }
            if ($a -eq $b) { continue }
            $tag = "~"
            if ($null -eq $a) { $tag = "+" }
            elseif ($null -eq $b) { $tag = "-" }
            Write-Host ("   [{0}] old {1,5}: {2}" -f $tag, ($k + 1), $a)
            Write-Host ("       new {0,5}: {2}" -f $tag, ($k + 1), $b)
            $shown++
        }
        if ($shown -eq 0) { Write-Host "   identical" -ForegroundColor DarkGray }
    }
}
