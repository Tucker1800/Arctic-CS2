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
    $bytes = [System.IO.File]::ReadAllBytes($script:path)
    $script:hasBom = ($bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF)
    $text = [System.IO.File]::ReadAllText($script:path)
    $script:eol = if ($text -match "`r`n") { "`r`n" } else { "`n" }
    $script:endsWith = $text.EndsWith("`n")
    $script:lines = [System.Collections.ArrayList]@($text -split "`r?`n")
    $script:hash = (Get-FileHash -LiteralPath $script:path -Algorithm SHA256).Hash
    Write-Host ("read {0} lines from {1}" -f $script:lines.Count, $script:path) -ForegroundColor DarkGray
}

function Save-It {
    if ((Get-FileHash -LiteralPath $script:path -Algorithm SHA256).Hash -ne $script:hash) {
        throw 'file changed on disk since read'
    }
    $bk = "$($script:path).bak-$(Get-Date -Format yyyyMMdd-HHmmss)"
    Copy-Item -LiteralPath $script:path -Destination $bk -Force
    $body = ($script:lines -join $script:eol)
    if ($script:endsWith) { $body += $script:eol }
    [System.IO.File]::WriteAllText($script:path, $body, (New-Object System.Text.UTF8Encoding($script:hasBom)))
    Write-Host "  wrote   $($script:path)" -ForegroundColor Green
    Write-Host "  backup  $bk" -ForegroundColor DarkGray
}

function Find-Line {
    param([string]$Rx, [int]$From = 0)
    for ($i = $From; $i -lt $script:lines.Count; $i++) { if ($script:lines[$i] -match $Rx) { return $i } }
    return -1
}

function Find-End {
    param([int]$S)
    $d = 0
    for ($i = $S; $i -lt $script:lines.Count; $i++) {
        $d += ([regex]::Matches($script:lines[$i], '\{')).Count
        $d -= ([regex]::Matches($script:lines[$i], '\}')).Count
        if ($i -gt $S -and $d -le 0) { return $i }
    }
    return -1
}

if (Get-Process devenv -ErrorAction SilentlyContinue) { Write-Host '  WARN    devenv running' -ForegroundColor Yellow }

Read-It
if ($null -eq $script:lines -or $script:lines.Count -eq 0) { throw 'read produced no lines' }

$rStart = Find-Line '\bResolveFrameAddress\s*\(\s*\)\s*\{'
if ($rStart -lt 0) { throw 'resolver not found' }
$rEnd = Find-End $rStart
if ($rEnd -lt 0) { throw 'resolver end not found' }

$decl = Find-Line '\bframeAddressResolved\b'
$emitFlag = ($decl -ge 0 -and $decl -lt $rStart)
if ($emitFlag) { Write-Host "  frameAddressResolved declared L$($decl+1) - will set it" -ForegroundColor DarkGray }
else { Write-Host '  frameAddressResolved not declared before resolver - assignment omitted' -ForegroundColor DarkGray }

$res = @'
std::uintptr_t ResolveFrameAddress() {
    static std::uintptr_t cached = 0;
    static bool done = false;
    if (done) return cached;

    auto* base = reinterpret_cast<std::uint8_t*>(snapshot->client);
    if (!base) return 0;                       // module not mapped yet: do not cache

    const std::uintptr_t anchor = reinterpret_cast<std::uintptr_t>(base) + 0xb628b0;
    constexpr std::uintptr_t kWindow = 0x80000;
    constexpr std::uintptr_t kStep   = 0x10;

    std::uintptr_t bestStrong = 0, bestStrongDelta = ~std::uintptr_t(0);
    std::uintptr_t bestAny = 0, bestAnyDelta = ~std::uintptr_t(0);
    int hits = 0, strong = 0;

    for (std::uintptr_t d = 0; d <= kWindow; d += kStep) {
        for (int dir = +1; dir >= -1; dir -= 2) {
            if (d == 0 && dir < 0) continue;
            const std::uintptr_t cand = anchor + static_cast<std::uintptr_t>(dir) * d;
            const auto* p = reinterpret_cast<const std::uint8_t*>(cand);
            if (!PrologueAt(p)) continue;
            const int score = StageDispatchScore(p);
            ++hits;
            if (score >= 3) ++strong;
            if (d < bestAnyDelta) { bestAnyDelta = d; bestAny = cand; }
            if (score >= 3 && d < bestStrongDelta) { bestStrongDelta = d; bestStrong = cand; }
            FrameDiag("cand=%llX dir=%d delta=%s%llX score=%d "
                      "b0=%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X",
                      (unsigned long long)cand, dir, dir > 0 ? "+" : "-", (unsigned long long)d, score,
                      p[0],p[1],p[2],p[3],p[4],p[5],p[6],p[7],p[8],p[9],
                      p[10],p[11],p[12],p[13],p[14],p[15],p[16],p[17],p[18],p[19]);
        }
        if (bestStrong && d > bestStrongDelta + 0x4000) break;
    }
    FrameDiag("resolve: hits=%d strong=%d bestStrong=%llX bestAny=%llX",
              hits, strong, (unsigned long long)bestStrong, (unsigned long long)bestAny);

    done = true;
    if (bestStrong) { cached = bestStrong; }
    else if (bestAny) { cached = bestAny; FrameDiag("resolve: weak-only match"); }
    else { cached = 0; FrameDiag("resolve: NO MATCH"); }
    // FLAGLINE
    return cached;
}
'@

if ($emitFlag) { $res = $res -replace '(?m)^\s*// FLAGLINE\s*$', '    frameAddressResolved = true;' }
else { $res = $res -replace '(?m)^\s*// FLAGLINE\s*$', '' }
$payload = $res -split "`r?`n"

$script:lines.RemoveRange($rStart, $rEnd - $rStart + 1)
$script:lines.InsertRange($rStart, $payload)

$joined = $script:lines -join "`n"
$checks = @(
    @{ N = 'static std::uintptr_t cached'; E = 1 },
    @{ N = 'if (done) return cached;';     E = 1 },
    @{ N = 'if (!base) return 0;';         E = 1 },
    @{ N = 'done = true;';                 E = 1 },
    @{ N = '0x33,0xED';                    E = 1 }
)
foreach ($c in $checks) {
    $n = ([regex]::Matches($joined, '(?<!\w)' + [regex]::Escape($c.N) + '(?!\w)')).Count
    if ($n -ne $c.E) { throw "verify failed: '$($c.N)' $n != $($c.E)" }
}
if ($emitFlag) {
    $n = ([regex]::Matches($joined, '(?<!\w)frameAddressResolved = true;(?!\w)')).Count
    if ($n -ne 1) { throw "flag assignment missing ($n)" }
}

Write-Host "--- patched resolver L$($rStart+1) ---" -ForegroundColor Yellow
for ($j = $rStart; $j -lt [Math]::Min($script:lines.Count, $rStart + 10); $j++) {
    Write-Host ("{0,5}  {1}" -f ($j + 1), $script:lines[$j])
}
Write-Host '...' -ForegroundColor DarkGray
$tail = [Math]::Max(0, $rStart + 32)
for ($j = $tail; $j -lt [Math]::Min($script:lines.Count, $tail + 8); $j++) {
    Write-Host ("{0,5}  {1}" -f ($j + 1), $script:lines[$j])
}

if (-not $Apply) { Write-Host "`nDRY RUN. Re-run with -Apply." -ForegroundColor Yellow; return }
Save-It