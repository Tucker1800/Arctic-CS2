#Requires -Version 5.1
<#
.SYNOPSIS
    Makes the Rage tab (index 7) bounds-safe.

.DESCRIPTION
    sidebar.category(7), sidebar.child(7), sidebar.adopt(7) and
    panelLayouts[7] all index past tables sized for 7 tabs. This clamps the
    read-only lookups, overrides the Rage heading (so the sidebar table never
    sees index 7), enlarges the writable arrays if they exist, and makes the
    config loader accept profiles saved with 7 tab pages.

.EXAMPLE
    .\Fix-RageIndex.ps1 -DryRun
    .\Fix-RageIndex.ps1
#>
[CmdletBinding()]
param(
    [string]$Root = '',
    [switch]$DryRun
)

$ErrorActionPreference = 'Stop'

# ---------------------------------------------------------------------------
# resolve root without ever passing an empty -Path
# ---------------------------------------------------------------------------
if ([string]::IsNullOrWhiteSpace($Root)) {
    if (-not [string]::IsNullOrWhiteSpace($PSScriptRoot)) {
        $Root = $PSScriptRoot
    } elseif (-not [string]::IsNullOrWhiteSpace($MyInvocation.MyCommand.Path)) {
        $Root = Split-Path -Path $MyInvocation.MyCommand.Path -Parent
    } else {
        $Root = (Get-Location).Path
    }
}
$resolved = Resolve-Path -Path $Root -ErrorAction SilentlyContinue
if (-not $resolved) { throw "Root not found: '$Root'" }
$Root = $resolved.Path.TrimEnd('\', '/')
Write-Host "Root: $Root"

function Get-Text {
    param([string]$File)
    $p = Join-Path -Path $Root -ChildPath $File
    if (-not (Test-Path -LiteralPath $p)) { return $null }
    return [System.IO.File]::ReadAllText($p)
}

function Save-Text {
    param([string]$File, [string]$Text)
    $p = Join-Path -Path $Root -ChildPath $File
    Copy-Item -LiteralPath $p -Destination ($p + '.bak') -Force
    [System.IO.File]::WriteAllText($p, $Text, (New-Object System.Text.UTF8Encoding($false)))
}

function New-Result {
    param([string]$Name, [string]$Status, [string]$Detail)
    return [pscustomobject]@{ Patch = $Name; Status = $Status; Detail = $Detail }
}

function Set-Patch {
    param(
        [string]$Name,
        [string]$File,
        [string]$Pattern,
        [object]$Replacement
    )
    $text = Get-Text $File
    if ($null -eq $text) { return (New-Result $Name 'SKIP' "missing $File") }

    $rx = [regex]::new($Pattern, [System.Text.RegularExpressions.RegexOptions]::Singleline)
    $count = $rx.Matches($text).Count
    if ($count -eq 0) { return (New-Result $Name 'SKIP' 'anchor not found') }
    if ($count -gt 1) { return (New-Result $Name 'SKIP' "$count matches, ambiguous") }

    if ($Replacement -is [scriptblock]) {
        $ev = [System.Text.RegularExpressions.MatchEvaluator]$Replacement.GetNewClosure()
    } else {
        $lit = [string]$Replacement
        $ev = [System.Text.RegularExpressions.MatchEvaluator]{ param($m) $lit }.GetNewClosure()
    }

    $new = $rx.Replace($text, $ev, 1)
    if ($new -eq $text) { return (New-Result $Name 'SKIP' 'no change') }
    if (-not $DryRun) { Save-Text $File $new }
    $detail = 'edited ' + $File
    if ($DryRun) { $detail = 'would edit ' + $File }
    return (New-Result $Name 'OK' $detail)
}

$results = New-Object System.Collections.Generic.List[object]

# ---------------------------------------------------------------------------
# Base_Menu.cpp: clamp the read-only sidebar lookups, keep the heading right
# ---------------------------------------------------------------------------
$results.Add((Set-Patch 'clamp-category' 'src/menu/Base_Menu.cpp' `
    'const auto& category = sidebar\.category\(activeTab\);' `
    'const auto& category = sidebar.category(activeTab < 7 ? activeTab : 6);'))

$results.Add((Set-Patch 'clamp-child' 'src/menu/Base_Menu.cpp' `
    'int child = sidebar\.child\(activeTab\);' `
    'int child = activeTab < 7 ? sidebar.child(activeTab) : 0;'))

# category.label was the only thing the sidebar provided for that line, so
# override the heading for Rage instead of editing the sidebar table.
$results.Add((Set-Patch 'rage-heading' 'src/menu/Base_Menu.cpp' `
    'const char\* heading = settingsSearch\[0\] \? "Search results" : category\.label;' `
    "const char* heading = settingsSearch[0] ? `"Search results`"`r`n                            : activeTab == 7 ? `"Rage`" : category.label;"))

# adopt() writes selected[tab]; clamp both call sites.
$results.Add((Set-Patch 'clamp-adopt-dock' 'src/menu/Base_Menu.cpp' `
    'if \(i != 1\)\s*\r?\n\s*sidebar\.adopt\(activeTab\);' `
    "if (i != 1 && activeTab < 7)`r`n                        sidebar.adopt(activeTab);"))

$results.Add((Set-Patch 'clamp-adopt-search' 'src/menu/Base_Menu.cpp' `
    '    sidebar\.adopt\(result\.tab\);' `
    '    if (result.tab < 7) sidebar.adopt(result.tab);'))

# ---------------------------------------------------------------------------
# NestedSidebar.hpp: grow the writable per-tab array if it is size 7
# ---------------------------------------------------------------------------
$sideText = Get-Text 'src/menu/NestedSidebar.hpp'
if ($null -eq $sideText) {
    $results.Add((New-Result 'sidebar-arrays' 'SKIP' 'missing src/menu/NestedSidebar.hpp'))
} else {
    $rxArr = [regex]::new('(selected\s*\[\s*)7(\s*\])')
    $rxStd = [regex]::new('(std::array\s*<\s*int\s*,\s*)7(\s*>)')
    $arrHits = ([regex]::Matches($sideText, 'selected\s*\[\s*7\s*\]')).Count
    $stdHits = ([regex]::Matches($sideText, 'std::array\s*<\s*int\s*,\s*7\s*>')).Count

    if (($arrHits + $stdHits) -eq 0) {
        $decl = [regex]::Matches($sideText, '[^\r\n]*selected[^\r\n]*') |
                ForEach-Object { $_.Value.Trim() } |
                Select-Object -First 3
        $detail = 'no size-7 declaration found'
        if ($decl) { $detail = 'found: ' + ($decl -join ' | ') }
        $results.Add((New-Result 'sidebar-arrays' 'SKIP' $detail))
    } else {
        $new = $sideText
        if ($arrHits -gt 0) {
            $new = $rxArr.Replace($new, { param($m) $m.Groups[1].Value + '8' + $m.Groups[2].Value })
        }
        if ($stdHits -gt 0) {
            $new = $rxStd.Replace($new, { param($m) $m.Groups[1].Value + '8' + $m.Groups[2].Value })
        }
        if ($new -ne $sideText) {
            if (-not $DryRun) { Save-Text 'src/menu/NestedSidebar.hpp' $new }
            $results.Add((New-Result 'sidebar-arrays' 'OK' "selected[] 7 -> 8 (array=$arrHits, std=$stdHits)"))
        } else {
            $results.Add((New-Result 'sidebar-arrays' 'SKIP' 'matched but no text change'))
        }
    }
}

# ---------------------------------------------------------------------------
# PanelLayouts.hpp: tab count 7 -> 8
# ---------------------------------------------------------------------------
$layoutText = Get-Text 'src/menu/PanelLayouts.hpp'
if ($null -eq $layoutText) {
    $results.Add((New-Result 'layouts-size' 'SKIP' 'missing src/menu/PanelLayouts.hpp'))
} else {
    $rxLayout = [regex]::new('(using\s+Layouts\s*=\s*std::array\s*<[^;]*?,\s*)7(\s*>)')
    if ($rxLayout.IsMatch($layoutText)) {
        $new = $rxLayout.Replace($layoutText, { param($m) $m.Groups[1].Value + '8' + $m.Groups[2].Value }, 1)
        if (-not $DryRun) { Save-Text 'src/menu/PanelLayouts.hpp' $new }
        $results.Add((New-Result 'layouts-size' 'OK' 'Layouts tab count 7 -> 8'))
    } else {
        $decl = [regex]::Matches($layoutText, '[^\r\n]*(Layouts|Tabs|Count)[^\r\n]*') |
                Select-Object -First 4 | ForEach-Object { $_.Value.Trim() }
        $detail = 'Layouts declaration not found'
        if ($decl) { $detail = 'found: ' + ($decl -join ' | ') }
        $results.Add((New-Result 'layouts-size' 'SKIP' $detail))
    }
}

# ---------------------------------------------------------------------------
# Settings.cpp: accept profiles saved with 7 tab pages
# ---------------------------------------------------------------------------
$results.Add((Set-Patch 'layouts-tolerant-check' 'src/settings/Settings.cpp' `
    'if \(!json\.is_array\(\) \|\| json\.size\(\) != result\.size\(\)\)' `
    'if (!json.is_array() || json.size() > result.size() || json.size() + 1 < result.size())'))

$results.Add((Set-Patch 'layouts-tolerant-loop' 'src/settings/Settings.cpp' `
    'for \(std::size_t tab = 0; tab < result\.size\(\); \+\+tab\) \{\s*\r?\n\s*if \(!json\[tab\]\.is_array\(\)' `
    ([scriptblock]{
        param($m)
        $m.Value.Replace('< result.size(); ++tab) {', '< json.size(); ++tab) {')
    })))

# ---------------------------------------------------------------------------
# report
# ---------------------------------------------------------------------------
Write-Host "`n=== report ==="
$results | Format-Table -AutoSize Patch, Status, Detail | Out-String | Write-Host

$skipped = @($results | Where-Object { $_.Status -ne 'OK' })
if ($skipped.Count -gt 0) {
    Write-Host "`nManual follow-ups:" -ForegroundColor Yellow
    foreach ($s in $skipped) {
        Write-Host ("  {0}: {1}" -f $s.Patch, $s.Detail)
    }
    Write-Host @"

  * layouts-size SKIP is the one that must be fixed by hand: panelLayouts[7]
    then reads past a std::array. Open src\menu\PanelLayouts.hpp and change
    the tab count in 'using Layouts = std::array<..., 7>;' to 8.

  * sidebar-arrays SKIP is harmless once clamp-adopt-* are applied: adopt(7)
    is guarded at both call sites, so selected[] is never written at index 7.

  * rage-heading SKIP means the Rage page shows the Player List heading.
    Cosmetic only. Find 'const char* heading =' in Base_Menu.cpp and add
    ': activeTab == 7 ? "Rage"' before the final ': category.label'.
"@
} else {
    Write-Host "`nAll patches applied. Rage (index 7) is bounds-safe." -ForegroundColor Green
}

if (-not $DryRun) { Write-Host "`nBackups: *.bak next to each edited file." }
