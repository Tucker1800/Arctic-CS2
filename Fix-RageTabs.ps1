#Requires -Version 5.1
<#
.SYNOPSIS
    Adds "Rage" to the tab label array so menu search can reach tab 7.

.DESCRIPTION
    SearchEntireMenu filters results with
        result.tab >= IM_ARRAYSIZE(tabs)
    so a 7-entry tabs[] silently hides every Rage search entry. This locates
    the declaration, reports its shape, and appends the label.

.EXAMPLE
    .\Fix-RageTabs.ps1 -DryRun
    .\Fix-RageTabs.ps1
#>
[CmdletBinding()]
param(
    [string]$Root = '',
    [switch]$DryRun
)

$ErrorActionPreference = 'Stop'

if ([string]::IsNullOrWhiteSpace($Root)) {
    if (-not [string]::IsNullOrWhiteSpace($PSScriptRoot)) { $Root = $PSScriptRoot }
    elseif (-not [string]::IsNullOrWhiteSpace($MyInvocation.MyCommand.Path)) {
        $Root = Split-Path -Path $MyInvocation.MyCommand.Path -Parent
    } else { $Root = (Get-Location).Path }
}
$Root = (Resolve-Path -Path $Root).Path.TrimEnd('\', '/')
Write-Host "Root: $Root`n"

$srcPath = Join-Path -Path $Root -ChildPath 'src'
$files = Get-ChildItem -Path $srcPath -Recurse -Include *.hpp, *.h, *.cpp -File |
         Where-Object { $_.FullName -notmatch '\\third_party\\' }

# Matches:  [static] [constexpr] [const] [inline] char* [const] tabs[] = { ... };
$rx = [regex]::new(
    '(?<decl>(?:static\s+)?(?:constexpr\s+|const\s+|inline\s+)*char\s*\*\s*(?:const\s*)?tabs\s*\[\s*\]\s*=\s*\{)' +
    '(?<body>[^}]*)(?<close>\})',
    [System.Text.RegularExpressions.RegexOptions]::Singleline)

$found = New-Object System.Collections.Generic.List[object]

foreach ($file in $files) {
    $text = [System.IO.File]::ReadAllText($file.FullName)
    foreach ($m in $rx.Matches($text)) {
        $body = $m.Groups['body'].Value
        $labels = [regex]::Matches($body, '"[^"]*"')
        $line = ($text.Substring(0, $m.Index) -split "`n").Count
        $rel = $file.FullName.Substring($Root.Length).TrimStart('\')
        $found.Add([pscustomobject]@{
            Path   = $file.FullName
            Rel    = $rel
            Line   = $line
            Count  = $labels.Count
            Labels = (($labels | ForEach-Object { $_.Value.Trim('"') }) -join ', ')
            Body   = $body
            HasRage = ($body -match '"Rage"')
            Text   = $text
            Match  = $m
        })
    }
}

if ($found.Count -eq 0) {
    Write-Host "No tabs[] declaration found. Showing every line mentioning 'tabs':" -ForegroundColor Yellow
    foreach ($file in $files) {
        Select-String -LiteralPath $file.FullName -Pattern 'tabs' |
            ForEach-Object {
                $rel = $file.FullName.Substring($Root.Length).TrimStart('\')
                Write-Host ("  {0}:{1}: {2}" -f $rel, $_.LineNumber, $_.Line.Trim())
            }
    }
    Write-Host @"

Add "Rage" as the last element of that array by hand. The array must have one
entry per tab, in tab order: Aimbot, Visuals, Skins, Misc, Settings, World,
Player List, Rage.
"@
    return
}

Write-Host "=== tabs[] declarations ==="
$found | Format-Table -AutoSize Rel, Line, Count, HasRage, Labels | Out-String | Write-Host

$target = $found | Where-Object { -not $_.HasRage -and $_.Count -eq 7 } | Select-Object -First 1
if (-not $target) {
    $already = @($found | Where-Object { $_.HasRage })
    if ($already.Count -gt 0) {
        Write-Host "Already contains `"Rage`": $($already[0].Rel):$($already[0].Line)" -ForegroundColor Green
    } else {
        Write-Host "Found $($found.Count) declaration(s) but none with 7 entries and no Rage." -ForegroundColor Yellow
        Write-Host "Adjust by hand using the table above."
    }
    return
}

$body = $target.Body.TrimEnd()
$decl = $target.Match.Groups['decl'].Value
$close = $target.Match.Groups['close'].Value
$replacement = $decl + $body + ', "Rage"' + $close

$updated = $target.Text.Remove($target.Match.Index, $target.Match.Length).Insert($target.Match.Index, $replacement)

Write-Host ""
Write-Host ("Patching {0}:{1}" -f $target.Rel, $target.Line)
Write-Host ("  before: {0}" -f ($target.Match.Value.Substring(0, [Math]::Min(120, $target.Match.Value.Length))))
Write-Host ("  after : {0}" -f ($replacement.Substring(0, [Math]::Min(120, $replacement.Length))))

if ($DryRun) {
    Write-Host "`nDryRun - nothing written." -ForegroundColor Yellow
    return
}

Copy-Item -LiteralPath $target.Path -Destination ($target.Path + '.bak') -Force
[System.IO.File]::WriteAllText($target.Path, $updated, (New-Object System.Text.UTF8Encoding($false)))
Write-Host "`nWrote $($target.Rel) (backup: $($target.Rel).bak)" -ForegroundColor Green

# confirm
$check = [System.IO.File]::ReadAllText($target.Path)
$m2 = $rx.Match($check)
if ($m2.Success -and $m2.Groups['body'].Value -match '"Rage"') {
    $n = ([regex]::Matches($m2.Groups['body'].Value, '"[^"]*"')).Count
    Write-Host "Verified: tabs[] now has $n entries including `"Rage`"." -ForegroundColor Green
    Write-Host "Rebuild, then the Rage entries appear in menu search."
} else {
    Write-Host "Verification failed - restore $($target.Rel).bak and patch by hand." -ForegroundColor Red
}
