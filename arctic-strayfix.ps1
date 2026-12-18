# Remove stray OnTargetLost pasted at namespace scope; ensure the proper one inside Gate; rebuild.
$ErrorActionPreference = 'Continue'
$runShip = $true

$path = 'src\aim\AimCore.hpp'
if (-not (Test-Path $path)) { Write-Host 'AimCore.hpp not found - run from the repo root' -ForegroundColor Red; return }
$path = (Resolve-Path $path).Path

git add -A 2>&1 | Out-Null
git commit -m 'backup before stray OnTargetLost removal' --quiet 2>&1 | Out-Null
if ($LASTEXITCODE -eq 0) { Write-Host 'backup commit created' } else { Write-Host 'no changes to commit' }

$lines = [System.Collections.Generic.List[string]]([IO.File]::ReadAllLines($path))

# Ground truth: print the region around the first OnTargetLost before touching anything.
$first = -1
for ($i = 0; $i -lt $lines.Count; ++$i) { if ($lines[$i] -match 'OnTargetLost') { $first = $i; break } }
if ($first -ge 0) {
    Write-Host '--- BEFORE: lines around the first OnTargetLost ---'
    $from = [Math]::Max(0, $first - 4); $to = [Math]::Min($lines.Count - 1, $first + 7)
    for ($i = $from; $i -le $to; ++$i) { Write-Host ('{0,4}: {1}' -f ($i + 1), $lines[$i]) }
} else { Write-Host 'no OnTargetLost found in file at all' }

$gateIdx = -1
for ($i = 0; $i -lt $lines.Count; ++$i) { if ($lines[$i] -match 'struct Gate') { $gateIdx = $i; break } }
Write-Host "struct Gate found at line $($gateIdx + 1)"

# Line-based surgery: drop any OnTargetLost block that lives before struct Gate
# or references the old rng member. Brace counting finds the exact block extent.
$out = New-Object System.Collections.Generic.List[string]
$i = 0; $removedBlocks = 0
while ($i -lt $lines.Count) {
    $line = $lines[$i]
    if ($gateIdx -ge 0 -and $i -lt $gateIdx -and ($line -match 'call this when the locked target' -or $line -match '// then in Ready')) { ++$i; continue }
    if ($line -match 'void OnTargetLost') {
        $depth = 0; $seenOpen = $false; $j = $i
        while ($j -lt $lines.Count) {
            $l = $lines[$j]
            $depth += ([regex]::Matches($l, '\{')).Count - ([regex]::Matches($l, '\}')).Count
            if ($l -match '\{') { $seenOpen = $true }
            ++$j
            if ($seenOpen -and $depth -le 0) { break }
            if (-not $seenOpen -and ($j - $i) -gt 8) { break }
        }
        $blockText = $lines[$i..($j - 1)] -join ' '
        $stray = ($i -lt $gateIdx) -or ($blockText -match 'rng\.Next$$' -and $blockText -notmatch 'reacquireRng')
        if ($stray) {
            if ($out.Count -gt 0 -and $out[$out.Count - 1] -match 'call this when the locked target') { $out.RemoveAt($out.Count - 1) }
            if ($j -lt $lines.Count -and $lines[$j] -match '// then in Ready') { ++$j }
            ++$removedBlocks
            Write-Host "removing stray OnTargetLost block (was at line $($i + 1))"
            $i = $j
            continue
        }
    }
    $out.Add($line); ++$i
}
if ($removedBlocks -gt 0) { [IO.File]::WriteAllLines($path, $out) } else { Write-Host 'no stray block found to remove' }

# Ensure the proper integration inside Gate exists (idempotent, per piece).
$text = [IO.File]::ReadAllText($path)
$changed = $false
if (-not $text.Contains('reacquireAt = 0;')) {
    if ($text.Contains('std::uint64_t target = 0, since = 0, jitterMs = 0;')) {
        $text = $text.Replace('std::uint64_t target = 0, since = 0, jitterMs = 0;', "std::uint64_t target = 0, since = 0, jitterMs = 0, reacquireAt = 0;`r`n        Rng reacquireRng{ 0xD1CEB0BAull };")
    } elseif ($text.Contains('std::uint64_t target = 0, since = 0;')) {
        $text = $text.Replace('std::uint64_t target = 0, since = 0;', "std::uint64_t target = 0, since = 0, jitterMs = 0, reacquireAt = 0;`r`n        Rng reacquireRng{ 0xD1CEB0BAull };")
    }
    $changed = $true; Write-Host '[OK] Gate reacquire members added'
}
if (-not $text.Contains('void OnTargetLost')) {
    $text = $text.Replace('bool Ready(std::uint64_t identity, std::uint64_t now, int delayMs) {', "// Brief human re-acquisition pause after the locked target is lost.`r`n        void OnTargetLost(std::uint64_t now) {`r`n            ClearTarget();`r`n            reacquireAt = now + 90 + (reacquireRng.Next() % 180); // 90-270 ms`r`n        }`r`n`r`n        bool Ready(std::uint64_t identity, std::uint64_t now, int delayMs) {")
    $changed = $true; Write-Host '[OK] OnTargetLost inserted inside Gate'
}
if (-not $text.Contains('if (now < reacquireAt) return false;')) {
    $text = $text.Replace('if (!identity) { ClearTarget(); return false; }', "if (!identity) { ClearTarget(); return false; }`r`n            if (now < reacquireAt) return false;")
    $changed = $true; Write-Host '[OK] Ready cooldown guard added'
}
if ($changed) { [IO.File]::WriteAllText($path, $text) }

Write-Host ''
Write-Host '--- AFTER: every remaining OnTargetLost / reacquire line ---'
$final = [IO.File]::ReadAllLines($path)
$found = 0
for ($k = 0; $k -lt $final.Count; ++$k) {
    if ($final[$k] -match 'OnTargetLost|reacquireAt|reacquireRng') { Write-Host ('{0,4}: {1}' -f ($k + 1), $final[$k].Trim()); ++$found }
}
if ($found -eq 0) { Write-Host '(none - integration was not added; tell me and paste the BEFORE section)' }

if ($runShip) {
    $ship = 'C:\Users\Owner\Documents\Cheating\Arctic-Loader\tools\ship2.ps1'
    if (Test-Path $ship) {
        Write-Host ''
        Write-Host '--- building via ship2.ps1 ---'
        Push-Location (Split-Path $ship)
        try { & $ship } finally { Pop-Location }
    } else { Write-Host 'ship2.ps1 not found; build manually' }
}
