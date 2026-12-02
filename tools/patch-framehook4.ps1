<#
  Self-contained. Full 20-byte FSN pattern + recursion-guarded Frame.
  DRY RUN unless -Apply.   -Apply / -Revert / -FrameName X
#>
[CmdletBinding()]
param(
    [string]$Repo = 'C:\Users\Owner\Documents\Cheating\Arctic-CS2',
    [switch]$Apply,
    [switch]$Revert,
    [string]$FrameName = 'Frame'
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$ok      = $false
$rStart  = -1
$fStart  = -1
$path    = Join-Path $Repo 'src\skins\SkinRuntime.cpp'

# ---------------- inlined file helpers ----------------
function Get-FhDoc {
    param([string]$Path)
    if (-not (Test-Path -LiteralPath $Path)) { throw "missing: $Path" }
    $bytes = [System.IO.File]::ReadAllBytes($Path)
    $hasBom = ($bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF)
    $text  = [System.IO.File]::ReadAllText($Path)
    $eol   = if ($text -match "`r`n") { "`r`n" } else { "`n" }
    [pscustomobject]@{
        Path     = (Resolve-Path -LiteralPath $Path).Path
        Lines    = [System.Collections.ArrayList]@($text -split "`r?`n")
        HasBom   = $hasBom
        Eol      = $eol
        EndsWith = $text.EndsWith("`n")
        Hash     = (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash
    }
}

function Set-FhDoc {
    param($Doc)
    $now = (Get-FileHash -LiteralPath $Doc.Path -Algorithm SHA256).Hash
    if ($now -ne $Doc.Hash) { throw "file changed on disk since read (VS open?). Re-run.`n  $($Doc.Path)" }
    $backup = "$($Doc.Path).bak-$(Get-Date -Format yyyyMMdd-HHmmss)"
    Copy-Item -LiteralPath $Doc.Path -Destination $backup -Force
    $body = ($Doc.Lines -join $Doc.Eol)
    if ($Doc.EndsWith) { $body += $Doc.Eol }
    [System.IO.File]::WriteAllText($Doc.Path, $body, (New-Object System.Text.UTF8Encoding($Doc.HasBom)))
    Write-Host "  wrote   $($Doc.Path)" -ForegroundColor Green
    Write-Host "  backup  $backup" -ForegroundColor DarkGray
}

function Find-FhLine {
    param($Doc, [string]$Regex, [int]$From = 0)
    for ($i = $From; $i -lt $Doc.Lines.Count; $i++) { if ($Doc.Lines[$i] -match $Regex) { return $i } }
    return -1
}

function Find-FhBlockEnd {
    param($Doc, [int]$StartIndex)
    $depth = 0
    for ($i = $StartIndex; $i -lt $Doc.Lines.Count; $i++) {
        $depth += ([regex]::Matches($Doc.Lines[$i], '\{')).Count
        $depth -= ([regex]::Matches($Doc.Lines[$i], '\}')).Count
        if ($i -gt $StartIndex -and $depth -le 0) { return $i }
    }
    return -1
}

function Get-FhBraceDelta {
    param([string]$Text)
    $d = 0; $i = 0; $n = $Text.Length
    while ($i -lt $n) {
        $c  = $Text[$i]
        $n1 = if ($i + 1 -lt $n) { $Text[$i + 1] } else { [char]0 }
        if ($c -eq [char]'/' -and $n1 -eq [char]'/') { $i += 2; while ($i -lt $n -and $Text[$i] -ne "`n") { $i++ } }
        elseif ($c -eq [char]'/' -and $n1 -eq [char]'*') { $i += 2; while ($i -lt $n - 1 -and -not ($Text[$i] -eq [char]'*' -and $Text[$i+1] -eq [char]'/')) { $i++ }; $i += 2 }
        elseif ($c -eq [char]'R' -and $n1 -eq [char]'"') { $i += 2; while ($i -lt $n - 1 -and -not ($Text[$i] -eq [char]')' -and $Text[$i+1] -eq [char]'"')) { $i++ }; $i += 2 }
        elseif ($c -eq [char]'"') { $i++; while ($i -lt $n) { if ($Text[$i] -eq [char]'\') { $i += 2; continue }; if ($Text[$i] -eq [char]'"') { $i++; break }; $i++ } }
        elseif ($c -eq [char]"'") { $i++; while ($i -lt $n) { if ($Text[$i] -eq [char]'\') { $i += 2; continue }; if ($Text[$i] -eq [char]"'") { $i++; break }; $i++ } }
        else { if ($c -eq [char]'{') { $d++ } elseif ($c -eq [char]'}') { $d-- }; $i++ }
    }
    return $d
}
# ---------------- end inlined helpers ----------------

if ($Revert) {
    $b = Get-ChildItem -LiteralPath (Split-Path $path) -Filter ((Split-Path $path -Leaf) + '.bak-*') |
         Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (-not $b) { throw 'no backup found' }
    Copy-Item -LiteralPath $b.FullName -Destination $path -Force
    Write-Host "reverted from $($b.Name)" -ForegroundColor Green
    return
}

if (Get-Process devenv -ErrorAction SilentlyContinue) {
    Write-Host '  WARN    devenv.exe is running; the hash guard will catch a clobber' -ForegroundColor Yellow
}

$doc  = Get-FhDoc $path
$orig = $doc.Lines.Count

# ---- pattern cross-check ----
$ph = Join-Path $Repo 'third_party\lootline\patterns.hpp'
$expected = '48 89 5C 24 ? 48 89 6C 24 ? 57 48 83 EC 40 48 8B F9 33 ED'
if (Test-Path -LiteralPath $ph) {
    $m = Select-String -LiteralPath $ph -Pattern 'FrameStageNotify\s*=\s*"([^"]+)"' | Select-Object -First 1
    if ($m) {
        $live = $m.Matches.Groups[1].Value.Trim()
        if ($live -ne $expected) {
            Write-Host '  WARN    patterns.hpp differs from the embedded pattern' -ForegroundColor Yellow
            Write-Host "          repo: $live" -ForegroundColor DarkGray
            Write-Host "          this: $expected" -ForegroundColor DarkGray
        } else { Write-Host '  pattern matches patterns.hpp' -ForegroundColor DarkGray }
    }
}

$baseDelta = Get-FhBraceDelta ($doc.Lines -join "`n")

# ---- drop a previously inserted helper block ----
$old = Find-FhLine $doc 'inline int StageDispatchScore\s*\('
if ($old -ge 0) {
    $top = -1; for ($i = $old; $i -ge 0; $i--) { if ($doc.Lines[$i] -match '^namespace\s*\{') { $top = $i; break } }
    $end = -1; for ($i = $old; $i -lt $doc.Lines.Count; $i++) { if ($doc.Lines[$i] -match '^\}\s*//\s*namespace') { $end = $i; break } }
    if ($top -ge 0 -and $end -gt $top) {
        $doc.Lines.RemoveRange($top, $end - $top + 1)
        Write-Host "  removed old helper block L$($top+1)-L$($end+1)" -ForegroundColor DarkGray
    }
}

# ---- payloads ----
$helpers = @'
namespace {
// Full FrameStageNotify prologue, 20 bytes. The trailing 48 8B F9 33 ED
// (mov rdi,rcx / xor ebp,ebp) is the discriminator; the 15-byte generic
// frame setup alone is what produced false positives.
constexpr std::uint8_t kFsnPat[] = {
    0x48,0x89,0x5C,0x24,0x00,0x48,0x89,0x6C,0x24,0x00,
    0x57,0x48,0x83,0xEC,0x40,0x48,0x8B,0xF9,0x33,0xED
};
constexpr std::uint8_t kFsnMask[] = {
    1,1,1,1,0,1,1,1,1,0,1,1,1,1,1,1,1,1,1,1
};
constexpr std::size_t kFsnLen = sizeof(kFsnPat);

inline bool PrologueAt(const std::uint8_t* p) {
    for (std::size_t i = 0; i < kFsnLen; ++i)
        if (kFsnMask[i] && p[i] != kFsnPat[i]) return false;
    return true;
}

inline int StageDispatchScore(const std::uint8_t* p) {
    int s = 0;
    for (std::size_t i = 0; i + 2 < 0x100; ++i) {
        if      (p[i] == 0x83 && p[i + 1] == 0xFA) s += 1;
        else if (p[i] == 0x81 && p[i + 1] == 0xFA) s += 2;
        else if (p[i] == 0xFF && p[i + 1] == 0x24) s += 3;
    }
    return s;
}
} // namespace
'@ -split "`r?`n"

$resolver = @'
std::uintptr_t ResolveFrameAddress() {
    auto* base = reinterpret_cast<std::uint8_t*>(snapshot->client);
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
    if (bestStrong) return bestStrong;
    if (bestAny) { FrameDiag("resolve: weak-only match"); return bestAny; }
    FrameDiag("resolve: NO MATCH");
    return 0;
}
'@ -split "`r?`n"

$frameBody = @'
    static thread_local int depth = 0;
    if (depth++ > 8) { FrameDiag("reentry>8"); --depth; return; }
    if (kFramePassthrough) { --depth; if (original) original(instance, stage); return; }
    __try { FrameBody(instance, stage); }
    __except (local_memory::Filter(GetExceptionCode())) {
        InterlockedIncrement(&g_frameFaults);
        if (original) original(instance, stage);
    }
    --depth;
'@ -split "`r?`n"

# ---- locate ----
$rStart = Find-FhLine $doc '\bResolveFrameAddress\s*\(\s*\)\s*\{'
if ($rStart -lt 0) { throw 'marker not found: ResolveFrameAddress' }
$rEnd = Find-FhBlockEnd $doc $rStart
if ($rEnd -lt 0) { throw 'marker not found: end of ResolveFrameAddress' }

$candsF = New-Object System.Collections.ArrayList
for ($i = 0; $i -lt $doc.Lines.Count; $i++) {
    $l = $doc.Lines[$i]
    if ($l -notmatch '^\s*(?:[A-Za-z_][\w:<>,\*&\s]*\s+)([A-Za-z_]\w*)\s*\(') { continue }
    $name = $Matches[1]
    if ($name -notmatch '(?i)frame') { continue }
    if ($name -in @('FrameBody','FrameDiag','ResolveFrameAddress','PrologueAt')) { continue }
    if ($l -match ';\s*$') { continue }
    $nxt = if ($i + 1 -lt $doc.Lines.Count) { $doc.Lines[$i + 1] } else { '' }
    if (-not ($l -match '\{\s*$' -or $nxt -match '^\s*\{')) { continue }
    [void]$candsF.Add([pscustomobject]@{ Index = $i; Name = $name })
}
$pick = $candsF | Where-Object Name -eq $FrameName | Select-Object -First 1
if (-not $pick) { $pick = $candsF | Where-Object { $doc.Lines[$_.Index] -match 'ClientFrameStage' } | Select-Object -First 1 }
if (-not $pick) { $pick = $candsF | Select-Object -First 1 }
if (-not $pick) { throw "no detour matched (saw: $(($candsF.Name | Select-Object -Unique) -join ', '))" }

$fStart = $pick.Index
$fEnd   = Find-FhBlockEnd $doc $fStart
if ($fEnd -lt 0) { throw "found $($pick.Name)() but not its closing brace" }
Write-Host ("markers: resolver L{0}-L{1}  detour {2} L{3}-L{4}" -f ($rStart+1), ($rEnd+1), $pick.Name, ($fStart+1), ($fEnd+1))

$sig = $doc.Lines[$fStart]
if ($sig -notmatch '\{\s*$') { $sig = "$sig {" }
$framePayload = @($sig) + $frameBody + @('}')

# ---- apply, highest index first ----
$edits = New-Object System.Collections.ArrayList
[void]$edits.Add([pscustomobject]@{ Start = $rStart; End = $rEnd; Payload = $resolver })
[void]$edits.Add([pscustomobject]@{ Start = $fStart; End = $fEnd; Payload = $framePayload })
foreach ($e in @($edits | Sort-Object Start -Descending)) {
    $doc.Lines.RemoveRange($e.Start, $e.End - $e.Start + 1)
    $doc.Lines.InsertRange($e.Start, $e.Payload)
}

$anchor = Find-FhLine $doc '\bResolveFrameAddress\s*\(\s*\)\s*\{'
if ($anchor -lt 0) { throw 'resolver lost after edit' }
$doc.Lines.InsertRange($anchor, $helpers)

# ---- verify ----
$joined = $doc.Lines -join "`n"
$frameText = $framePayload -join "`n"

$frameChecks = @(
    @{ N = 'if (depth++ > 8)';           E = 1 },
    @{ N = 'original(instance, stage)';   E = 2 },
    @{ N = 'FrameBody(instance, stage)';  E = 1 },
    @{ N = '--depth;';                    E = 3 }
)
$fileChecks = @(
    @{ N = 'constexpr std::uint8_t kFsnPat[]'; E = 1 },
    @{ N = 'sizeof(kFsnPat)';                  E = 1 },
    @{ N = 'p[i] != kFsnPat[i]';               E = 1 },
    @{ N = '0x33,0xED';                        E = 1 },
    @{ N = 'kWindow = 0x80000';                E = 1 },
    @{ N = '0xb628b0';                         E = 1 },
    @{ N = 'reentry>8';                        E = 1 },
    @{ N = 'kFramePassthrough) { --depth;';    E = 1 },
    @{ N = 'Patterns::FrameStageNotify()';     E = 0 }
)
foreach ($c in $frameChecks) {
    $rx = '(?<!\w)' + [regex]::Escape($c.N) + '(?!\w)'
    $n  = ([regex]::Matches($frameText, $rx)).Count
    if ($n -ne $c.E) { throw "verify failed (detour): '$($c.N)' count $n, expected $($c.E)" }
}
foreach ($c in $fileChecks) {
    $rx = '(?<!\w)' + [regex]::Escape($c.N) + '(?!\w)'
    $n  = ([regex]::Matches($joined, $rx)).Count
    if ($n -ne $c.E) { throw "verify failed (file): '$($c.N)' count $n, expected $($c.E)" }
}
$delta = Get-FhBraceDelta $joined
$ok = ($delta -eq $baseDelta)
Write-Host ("lines {0} -> {1}, brace delta {2} vs baseline {3}: {4}" -f $orig, $doc.Lines.Count, $delta, $baseDelta, $(if ($ok) { 'OK' } else { 'MISMATCH' })) `
    -ForegroundColor $(if ($ok) { 'Green' } else { 'Red' })

Write-Host '--- patched resolver ---' -ForegroundColor Yellow
for ($i = 0; $i -lt $doc.Lines.Count; $i++) {
    if ($doc.Lines[$i] -match '^\s*namespace\s*\{' -and $doc.Lines[$i + 1] -match 'Full FrameStageNotify prologue') {
        for ($j = $i; $j -lt [Math]::Min($doc.Lines.Count, $i + 44); $j++) { Write-Host ("{0,5}  {1}" -f ($j + 1), $doc.Lines[$j]) }
        break
    }
}
Write-Host '--- new detour ---' -ForegroundColor Yellow
$k = Find-FhLine $doc 'reentry>8'
for ($j = [Math]::Max(0, $k - 2); $j -lt [Math]::Min($doc.Lines.Count, $k + 12); $j++) { Write-Host ("{0,5}  {1}" -f ($j + 1), $doc.Lines[$j]) }

if (-not $Apply) { Write-Host "`nDRY RUN - not written. Re-run with -Apply." -ForegroundColor Yellow; return }
if (-not $ok) { Write-Host 'brace delta mismatch, not written' -ForegroundColor Red; return }
Set-FhDoc $doc