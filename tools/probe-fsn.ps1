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

if (Get-Process devenv -ErrorAction SilentlyContinue) { Write-Host '  WARN    devenv running' -ForegroundColor Yellow }
Read-It

# ---- 1. widen the dispatch score ----
$s1 = Find-Line 'p\[i\] == 0x83 && p\[i \+ 1\] == 0xFA'
$s2 = Find-Line 'p\[i\] == 0x81 && p\[i \+ 1\] == 0xFA'
if ($s1 -lt 0 -or $s2 -lt 0) { throw 'score lines not found' }
$script:lines[$s1] = '                if (p[i] == 0x83 && p[i + 1] >= 0xF8)++s;'
$script:lines[$s2] = '                else if (p[i] == 0x81 && p[i + 1] >= 0xF8)s += 2;'
$c = Find-Line 'The body switches on the stage argument, which arrives in EDX'
if ($c -ge 0) {
    $script:lines[$c] = '        // The body switches on the stage argument. It is normally copied out of'
    $script:lines.Insert($c + 1, '        // EDX first, so match cmp r32,imm across the whole register file, not just EDX.')
    Write-Host '  score widened to any cmp r32,imm' -ForegroundColor DarkGray
}

# ---- 2. probe the stage values ----
$p = Find-Line 'if \(kFramePassthrough\) \{ --depth; if \(original\)'
if ($p -lt 0) { throw 'passthrough line not found' }
$probe = @'
    static std::atomic<int> probe{ 0 };
    if (const int n = probe.fetch_add(1, std::memory_order_relaxed); n < 24) {
        std::ofstream probeLog("C:/Users/Owner/Documents/Cheating/Arctic-CS2/framediag.txt", std::ios::app);
        probeLog << "hit stage=" << stage << "\n";
    }
'@ -split "`r?`n"
$script:lines.InsertRange($p, $probe)
Write-Host "  probe inserted at L$($p+1)" -ForegroundColor DarkGray

$joined = $script:lines -join "`n"
foreach ($chk in @(
    @{ N = 'p[i + 1] >= 0xF8';  E = 2 },
    @{ N = 'probe.fetch_add';   E = 1 },
    @{ N = 'hit stage=';        E = 1 }
)) {
    $n = ([regex]::Matches($joined, '(?<!\w)' + [regex]::Escape($chk.N) + '(?!\w)')).Count
    if ($n -ne $chk.E) { throw "verify failed: '$($chk.N)' $n != $($chk.E)" }
}
$open = ([regex]::Matches($joined, '\{')).Count
$close = ([regex]::Matches($joined, '\}')).Count
$ok = ($open -eq $close)
Write-Host ("braces {0}/{1} -> {2}" -f $open, $close, $(if ($ok) { 'BALANCED' } else { 'UNBALANCED' })) -ForegroundColor $(if ($ok) { 'Green' } else { 'Red' })
Write-Host '--- probe ---' -ForegroundColor Yellow
for ($j = $p - 2; $j -lt [Math]::Min($script:lines.Count, $p + 10); $j++) { Write-Host ("{0,5}  {1}" -f ($j + 1), $script:lines[$j]) }

if (-not $Apply) { Write-Host "`nDRY RUN. Re-run with -Apply." -ForegroundColor Yellow; return }
if (-not $ok) { return }
Save-It