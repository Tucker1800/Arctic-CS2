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
function Find-End {
    param([int]$S)
    $d = 0
    for ($i = $S; $i -lt $script:lines.Count; $i++) {
        $d += ([regex]::Matches($script:lines[$i], '\{')).Count - ([regex]::Matches($script:lines[$i], '\}')).Count
        if ($i -gt $S -and $d -le 0) { return $i }
    }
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

$rStart = Find-Line '\bbool ResolveFrameAddress\s*\(\s*\)\s*\{'
if ($rStart -lt 0) { throw 'resolver not found (expected bool ResolveFrameAddress())' }
$rEnd = Find-End $rStart
if ($rEnd -lt 0) { throw 'resolver end not found' }

$fStart = Find-Line 'void __fastcall Frame\('
if ($fStart -lt 0) { throw 'Frame not found' }
$fEnd = Find-End $fStart
if ($fEnd -lt 0) { throw 'Frame end not found' }

$oldFrame = $script:lines[$fStart..$fEnd] -join "`n"
$hasTrailing = ([regex]::Matches($oldFrame, 'original\(instance, stage\)')).Count -ge 2
Write-Host ("markers: resolver L{0}-L{1}  Frame L{2}-L{3}  trailingCall={4}" -f ($rStart+1), ($rEnd+1), ($fStart+1), ($fEnd+1), $hasTrailing)

$res = @'
    bool ResolveFrameAddress() {
        if (frameAddressResolved)return frameAddress != nullptr;
        const auto snapshot = runtime_offsets::Current();
        if (!snapshot)return false;
        const auto offset = build_compatibility::FrameStageOffset(snapshot->build);
        const auto expected = offset ? snapshot->client + offset : 0;
        // 14201 is past the known table. Anchor on the newest verified RVA (14197)
        // and walk outward, nearest first, requiring the full 20-byte prologue:
        // the 15-byte generic frame setup alone matches far too much.
        const auto anchor = snapshot->client + 0xb628b0;
        const auto looksLikeEntry = [](const std::uint8_t* p) {
            return p[0] == 0x48 && p[1] == 0x89 && p[2] == 0x5C && p[3] == 0x24 &&
                p[5] == 0x48 && p[6] == 0x89 && p[7] == 0x6C && p[8] == 0x24 &&
                p[10] == 0x57 && p[11] == 0x48 && p[12] == 0x83 && p[13] == 0xEC && p[14] == 0x40 &&
                p[15] == 0x48 && p[16] == 0x8B && p[17] == 0xF9 && p[18] == 0x33 && p[19] == 0xED;
        };
        // The body switches on the stage argument, which arrives in EDX (this in RCX).
        const auto dispatchScore = [](const std::uint8_t* p) {
            int s = 0;
            for (std::size_t i = 0; i + 2 < 0x100; ++i) {
                if (p[i] == 0x83 && p[i + 1] == 0xFA)++s;
                else if (p[i] == 0x81 && p[i + 1] == 0xFA)s += 2;
                else if (p[i] == 0xFF && p[i + 1] == 0x24)s += 3;
            }
            return s;
        };
        frameAddressResolved = true;
        std::ofstream log("C:/Users/Owner/Documents/Cheating/Arctic-CS2/framediag.txt", std::ios::app);
        std::uintptr_t strong = 0, weak = 0;
        int strongScore = 0, total = 0;
        for (std::ptrdiff_t delta = 0; delta <= 0x80000; delta += 0x10) {
            for (int sign = 0; sign < 2; ++sign) {
                if (!delta && sign)continue;
                const auto candidate = anchor + (sign ? -delta : delta);
                const auto* bytes = reinterpret_cast<const std::uint8_t*>(candidate);
                if (!looksLikeEntry(bytes))continue;
                const int score = dispatchScore(bytes);
                ++total;
                log << "cand=" << std::hex << (candidate - snapshot->client)
                    << " dir=" << (sign ? '-' : '+') << " delta=" << std::dec << delta
                    << " score=" << score << " b0=";
                for (int i = 0; i < 20; ++i)log << std::hex << std::setw(2) << std::setfill('0') << int(bytes[i]);
                log << "\n";
                if (score >= 3 && !strong) { strong = candidate; strongScore = score; }
                if (!weak)weak = candidate;
            }
            if (strong && delta > 0x4000)break;
        }
        log << "resolve: anchor=" << std::hex << (anchor - snapshot->client)
            << " total=" << std::dec << total
            << " strong=" << std::hex << (strong ? strong - snapshot->client : 0)
            << " weak=" << std::hex << (weak ? weak - snapshot->client : 0) << "\n";
        log.flush();
        if (strong) {
            log << "resolve: accepted strong (score " << std::dec << strongScore << ")\n";
            frameAddress = reinterpret_cast<void*>(strong);
            return true;
        }
        if (weak) {
            log << "resolve: weak-only match\n";
            frameAddress = reinterpret_cast<void*>(weak);
            return true;
        }
        char clientName[11]; Dec(kClientDll, clientName);
        const auto scanned = M::FindPattern(clientName, Patterns::FrameStageNotify);
        if (!scanned) {
            SetStatus(Lit(kStFrameEntry));
            return false;
        }
        // Past the table there is no expected RVA to compare against, so the
        // pattern hit is validated against the full prologue before trusting it.
        if (expected && reinterpret_cast<uintptr_t>(scanned) != expected) {
            log << "pattern=" << std::hex << (reinterpret_cast<uintptr_t>(scanned) - snapshot->client)
                << " != expected=" << std::hex << (expected - snapshot->client) << "\n";
            SetStatus(Lit(kStFrameEntry));
            return false;
        }
        if (!looksLikeEntry(reinterpret_cast<const std::uint8_t*>(scanned))) {
            log << "pattern=" << std::hex << (reinterpret_cast<uintptr_t>(scanned) - snapshot->client)
                << " rejected: prologue mismatch\n";
            SetStatus(Lit(kStFrameEntry));
            return false;
        }
        frameAddress = scanned;
        return true;
    }
'@ -split "`r?`n"

$sig = $script:lines[$fStart]
if ($sig -notmatch '\{\s*$') { $sig = "$sig {" }
if ($hasTrailing) {
    $frameBody = @'
    static thread_local int depth = 0;
    if (depth++ > 8) { --depth; return; }
    if (kFramePassthrough) { --depth; if (original) original(instance, stage); return; }
    __try { FrameBody(instance, stage); }
    __except (local_memory::Filter(GetExceptionCode())) {
        InterlockedIncrement(&g_frameFaults);
        --depth;
        if (original) original(instance, stage);
        return;
    }
    --depth;
    if (original) original(instance, stage);
'@ -split "`r?`n"
} else {
    $frameBody = @'
    static thread_local int depth = 0;
    if (depth++ > 8) { --depth; return; }
    if (kFramePassthrough) { --depth; if (original) original(instance, stage); return; }
    __try { FrameBody(instance, stage); }
    __except (local_memory::Filter(GetExceptionCode())) {
        InterlockedIncrement(&g_frameFaults);
        if (original) original(instance, stage);
    }
    --depth;
'@ -split "`r?`n"
}
$framePayload = @($sig) + $frameBody + @('}')

$edits = New-Object System.Collections.ArrayList
[void]$edits.Add([pscustomobject]@{ Start = $rStart; End = $rEnd; Payload = $res })
[void]$edits.Add([pscustomobject]@{ Start = $fStart; End = $fEnd; Payload = $framePayload })
foreach ($e in @($edits | Sort-Object Start -Descending)) {
    $script:lines.RemoveRange($e.Start, $e.End - $e.Start + 1)
    $script:lines.InsertRange($e.Start, $e.Payload)
}

$joined = $script:lines -join "`n"
foreach ($c in @(
    @{ N = 'looksLikeEntry';        E = 3 },
    @{ N = '0x33 && p[19] == 0xED'; E = 1 },
    @{ N = '0xb628b0';              E = 1 },
    @{ N = 'delta <= 0x80000';      E = 1 },
    @{ N = 'dispatchScore';         E = 2 },
    @{ N = 'frameAddressResolved = true;'; E = 1 },
    @{ N = 'original(instance, stage)';    E = $(if ($hasTrailing) { 6 } else { 5 }) }
)) {
    $n = ([regex]::Matches($joined, '(?<!\w)' + [regex]::Escape($c.N) + '(?!\w)')).Count
    if ($n -ne $c.E) { throw "verify failed: '$($c.N)' $n != $($c.E)" }
}

$open = ([regex]::Matches($joined, '\{')).Count
$close = ([regex]::Matches($joined, '\}')).Count
$ns = Find-Line '^\s*namespace\s+skin_runtime\s*\{'
$dRes = Depth-At (Find-Line '\bbool ResolveFrameAddress')
$dFrame = Depth-At (Find-Line 'void __fastcall Frame\(')
$ok = ($open -eq $close) -and ($ns -ge 0) -and ((Depth-At $ns) -eq 0) -and ($dRes -eq 1) -and ($dFrame -eq 1)
Write-Host ("braces {0}/{1} | depth skin_runtime={2} resolver={3} frame={4} -> {5}" -f `
    $open, $close, (Depth-At $ns), $dRes, $dFrame, $(if ($ok) { 'OK' } else { 'FAIL' })) `
    -ForegroundColor $(if ($ok) { 'Green' } else { 'Red' })

Write-Host '--- new Frame ---' -ForegroundColor Yellow
$k = Find-Line 'reentry>8|depth\+\+ > 8'
for ($j = $k - 1; $j -lt [Math]::Min($script:lines.Count, $k + 14); $j++) { Write-Host ("{0,5}  {1}" -f ($j + 1), $script:lines[$j]) }

if (-not $Apply) { Write-Host "`nDRY RUN. Re-run with -Apply." -ForegroundColor Yellow; return }
if (-not $ok) { return }
Save-It
