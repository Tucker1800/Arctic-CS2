[CmdletBinding()]
param(
    [string]$Repo = 'C:\Users\Owner\Documents\Cheating\Arctic-CS2',
    [switch]$Apply
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$script:path = Join-Path $Repo 'src\skins\SkinRuntime.cpp'
$script:lines = $null; $script:hasBom = $false; $script:eol = "`n"; $script:endsWith = $false; $script:hash = ''

function Read-It {
    $b = [System.IO.File]::ReadAllBytes($script:path)
    $script:hasBom = ($b.Length -ge 3 -and $b[0] -eq 0xEF -and $b[1] -eq 0xBB -and $b[2] -eq 0xBF)
    $t = [System.IO.File]::ReadAllText($script:path)
    $script:eol = if ($t -match "`r`n") { "`r`n" } else { "`n" }
    $script:endsWith = $t.EndsWith("`n")
    $script:lines = [System.Collections.ArrayList]@($t -split "`r?`n")
    $script:hash = (Get-FileHash -LiteralPath $script:path -Algorithm SHA256).Hash
    Write-Host ("read {0} lines" -f $script:lines.Count) -ForegroundColor DarkGray
}
function Save-It {
    if ((Get-FileHash -LiteralPath $script:path -Algorithm SHA256).Hash -ne $script:hash) { throw 'file changed on disk' }
    $bk = "$($script:path).bak-$(Get-Date -Format yyyyMMdd-HHmmss)"
    Copy-Item -LiteralPath $script:path -Destination $bk -Force
    $body = ($script:lines -join $script:eol); if ($script:endsWith) { $body += $script:eol }
    [System.IO.File]::WriteAllText($script:path, $body, (New-Object System.Text.UTF8Encoding($script:hasBom)))
    Write-Host "  wrote / backup $bk" -ForegroundColor Green
}
function Find-Line {
    param([string]$Rx, [int]$From = 0)
    for ($i = $From; $i -lt $script:lines.Count; $i++) { if ($script:lines[$i] -match $Rx) { return $i } }
    return -1
}
function Depth-At {
    param([int]$Index)
    $d = 0
    for ($i = 0; $i -lt $Index; $i++) {
        $d += ([regex]::Matches($script:lines[$i], '\{')).Count - ([regex]::Matches($script:lines[$i], '\}')).Count
    }
    return $d
}

if (Get-Process devenv -ErrorAction SilentlyContinue) { Write-Host '  WARN    devenv running' -ForegroundColor Yellow }
Read-It

# ---- 1. drop the EOF close added earlier ----
$last = $script:lines.Count - 1
while ($last -ge 0 -and $script:lines[$last].Trim() -eq '') { $last-- }
if ($script:lines[$last].Trim() -ne '} // namespace') { throw "last non-blank line is not '}} // namespace': '$($script:lines[$last])'" }
$script:lines.RemoveAt($last)
Write-Host "  removed EOF close at L$($last+1)" -ForegroundColor DarkGray

# ---- 2. close the anonymous namespace before skin_runtime ----
$ns = Find-Line '^namespace skin_runtime\s*\{'
if ($ns -lt 0) { throw 'namespace skin_runtime opener not found' }
$d = Depth-At $ns
if ($d -ne 1) { throw "expected depth 1 at skin_runtime opener, got $d" }
$script:lines.Insert($ns, '} // namespace')
Write-Host "  closed anonymous namespace before L$($ns+1)" -ForegroundColor DarkGray

# ---- 3. fopen -> fopen_s ----
$f = Find-Line 'std::fopen\(file, "a"\)'
if ($f -lt 0) { throw 'std::fopen call not found' }
$script:lines[$f]     = '    FILE* f = nullptr;'
$script:lines[$f + 1] = '    if (fopen_s(&f, file, "a") != 0 || !f) return;'
Write-Host "  fopen -> fopen_s at L$($f+1)" -ForegroundColor DarkGray

# ---- verify ----
$joined = $script:lines -join "`n"
foreach ($c in @(
    @{ N = 'fopen_s(&f, file, "a")';  E = 1 },
    @{ N = 'std::fopen';              E = 0 },
    @{ N = 'inline void FrameDiag';   E = 1 },
    @{ N = 'runtime_offsets::Current()'; E = 6 },
    @{ N = '} // namespace';          E = 2 }
)) {
    $n = ([regex]::Matches($joined, '(?<!\w)' + [regex]::Escape($c.N) + '(?!\w)')).Count
    if ($n -ne $c.E) { throw "verify failed: '$($c.N)' $n != $($c.E)" }
}

$open  = ([regex]::Matches($joined, '\{')).Count
$close = ([regex]::Matches($joined, '\}')).Count
$bal = ($open -eq $close)

$ns2 = Find-Line '^namespace skin_runtime\s*\{'
$dNs = Depth-At $ns2
$dFrame = Depth-At (Find-Line 'void __fastcall Frame\(')
$dRes = Depth-At (Find-Line '\bResolveFrameAddress\s*\(\s*\)\s*\{')
Write-Host ("braces {0}/{1} {2} | depth skin_runtime={3} frame={4} resolver={5}" -f $open, $close, $(if ($bal) { 'BALANCED' } else { 'UNBALANCED' }), $dNs, $dFrame, $dRes) `
    -ForegroundColor $(if ($bal -and $dNs -eq 0 -and $dFrame -eq 1 -and $dRes -eq 1) { 'Green' } else { 'Red' })

$ok = $bal -and $dNs -eq 0 -and $dFrame -eq 1 -and $dRes -eq 1
if (-not $ok) { Write-Host 'structural check failed - not writing' -ForegroundColor Red }

Write-Host '--- boundary ---' -ForegroundColor Yellow
for ($j = $ns2 - 4; $j -lt [Math]::Min($script:lines.Count, $ns2 + 3); $j++) { Write-Host ("{0,5}  {1}" -f ($j + 1), $script:lines[$j]) }
Write-Host '--- fopen ---' -ForegroundColor Yellow
for ($j = $f - 2; $j -lt [Math]::Min($script:lines.Count, $f + 4); $j++) { Write-Host ("{0,5}  {1}" -f ($j + 1), $script:lines[$j]) }
Write-Host '--- tail ---' -ForegroundColor Yellow
for ($j = [Math]::Max(0, $script:lines.Count - 6); $j -lt $script:lines.Count; $j++) { Write-Host ("{0,5}  {1}" -f ($j + 1), $script:lines[$j]) }

if (-not $Apply) { Write-Host "`nDRY RUN. Re-run with -Apply." -ForegroundColor Yellow; return }
if (-not $ok) { return }
Save-It