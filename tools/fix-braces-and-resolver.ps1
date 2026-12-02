[CmdletBinding()]
param(
    [string]$Repo = 'C:\Users\Owner\Documents\Cheating\Arctic-CS2',
    [switch]$Apply
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$script:path = Join-Path $Repo 'src\skins\SkinRuntime.cpp'
$script:lines = $null
$script:hasBom = $false
$script:eol = "`n"
$script:endsWith = $false
$script:hash = ''

function Read-It {
    if (-not (Test-Path -LiteralPath $script:path)) { throw "missing: $($script:path)" }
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
    if ((Get-FileHash -LiteralPath $script:path -Algorithm SHA256).Hash -ne $script:hash) { throw 'file changed on disk since read' }
    $bk = "$($script:path).bak-$(Get-Date -Format yyyyMMdd-HHmmss)"
    Copy-Item -LiteralPath $script:path -Destination $bk -Force
    $body = ($script:lines -join $script:eol)
    if ($script:endsWith) { $body += $script:eol }
    [System.IO.File]::WriteAllText($script:path, $body, (New-Object System.Text.UTF8Encoding($script:hasBom)))
    Write-Host "  wrote   $($script:path)" -ForegroundColor Green
    Write-Host "  backup  $bk" -ForegroundColor DarkGray
}
function Find-Line {
    param([string]$Rx)
    for ($i = 0; $i -lt $script:lines.Count; $i++) { if ($script:lines[$i] -match $Rx) { return $i } }
    return -1
}

if (Get-Process devenv -ErrorAction SilentlyContinue) { Write-Host '  WARN    devenv running' -ForegroundColor Yellow }
Read-It

# ---- 1. resolver: fetch the snapshot itself ----
$old = 'auto* base = reinterpret_cast<std::uint8_t*>(snapshot->client);'
$i = Find-Line ([regex]::Escape($old))
if ($i -lt 0) { throw "anchor line not found: $old" }
$new = @(
    'const auto offsets = runtime_offsets::Current();',
    'if (!offsets || !offsets->client) return 0;   // module not mapped yet: do not cache',
    'auto* base = reinterpret_cast<std::uint8_t*>(offsets->client);'
)
$script:lines.RemoveAt($i)
$script:lines.InsertRange($i, $new)
Write-Host "  resolver snapshot fetch fixed at L$($i+1)" -ForegroundColor DarkGray

# ---- 2. restore the missing namespace close ----
$last = $script:lines.Count - 1
while ($last -ge 0 -and $script:lines[$last].Trim() -eq '') { $last-- }
if ($last -lt 0) { throw 'file is empty' }
if ($script:lines[$last].Trim() -ne '}') { throw "last non-blank line is not a brace close: '$($script:lines[$last])'" }

$nsIdx = Find-Line '^namespace\s+([A-Za-z_]\w*)\s*\{'
$nsName = if ($nsIdx -ge 0) { [regex]::Match($script:lines[$nsIdx], '^namespace\s+([A-Za-z_]\w*)').Groups[1].Value } else { '' }
$closeLine = if ($nsName) { "} // namespace $nsName" } else { '}' }
$script:lines.Insert($last + 1, $closeLine)
Write-Host "  inserted close after L$($last+1): $closeLine" -ForegroundColor DarkGray

# ---- 3. verify ----
$joined = $script:lines -join "`n"
foreach ($c in @(
    @{ N = 'runtime_offsets::Current()'; E = 6 },
    @{ N = '!offsets->client';           E = 1 },
    @{ N = 'snapshot->client';           E = 0 },
    @{ N = 'cached = 0;';                E = 2 },
    @{ N = '0x33,0xED';                  E = 1 }
)) {
    $n = ([regex]::Matches($joined, '(?<!\w)' + [regex]::Escape($c.N) + '(?!\w)')).Count
    if ($n -ne $c.E) { throw "verify failed: '$($c.N)' $n != $($c.E)" }
}

$open  = ([regex]::Matches($joined, '\{')).Count
$close = ([regex]::Matches($joined, '\}')).Count
$ok = ($open -eq $close)
Write-Host ("braces: {0} open / {1} close -> {2}" -f $open, $close, $(if ($ok) { 'BALANCED' } else { 'UNBALANCED' })) `
    -ForegroundColor $(if ($ok) { 'Green' } else { 'Red' })

Write-Host '--- resolver head ---' -ForegroundColor Yellow
$r = Find-Line '\bResolveFrameAddress\s*\(\s*\)\s*\{'
for ($j = $r; $j -lt [Math]::Min($script:lines.Count, $r + 12); $j++) { Write-Host ("{0,5}  {1}" -f ($j + 1), $script:lines[$j]) }
Write-Host '--- tail ---' -ForegroundColor Yellow
for ($j = [Math]::Max(0, $script:lines.Count - 8); $j -lt $script:lines.Count; $j++) { Write-Host ("{0,5}  {1}" -f ($j + 1), $script:lines[$j]) }

if (-not $Apply) { Write-Host "`nDRY RUN. Re-run with -Apply." -ForegroundColor Yellow; return }
if (-not $ok) { Write-Host 'unbalanced, not written' -ForegroundColor Red; return }
Save-It