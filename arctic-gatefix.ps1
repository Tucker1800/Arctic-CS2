# Fix misplaced OnTargetLost snippet + integrate it correctly into Gate. Idempotent.
$ErrorActionPreference = 'Continue'
$runShip = $true   # flip to $false to skip the build/ship step

$aimCore = 'src\aim\AimCore.hpp'
if (-not (Test-Path $aimCore)) { Write-Host "AimCore.hpp not found - run from repo root" -ForegroundColor Red; return }

git add -A 2>&1 | Out-Null
git commit -m 'backup before OnTargetLost fix' --quiet 2>&1 | Out-Null
if ($LASTEXITCODE -eq 0) { Write-Host 'backup commit created' } else { Write-Host 'no changes to commit' }

$t = [IO.File]::ReadAllText((Resolve-Path $aimCore))
$orig = $t

# 1. Remove the snippet pasted at namespace scope (its identifiers only exist in Gate).
$t = [regex]::Replace($t, '(?s)[ \t]*// call this when the locked target dies or leaves the cone[ \t]*\r?\n[ \t]*void OnTargetLost$$std::uint64_t now$$ \{[^{}]*\}[ \t]*\r?\n(?:[ \t]*// then in Ready$$$$: if $$now < reacquireAt$$ return false;[ \t]*\r?\n?)?', '')
# fallback: bare function body (matches the old rng.Next, not the new reacquireRng.Next)
$t = [regex]::Replace($t, '(?s)[ \t]*void OnTargetLost$$std::uint64_t now$$ \{[^{}]*$$rng\.Next$$$$ % 180$$[^{}]*\}[ \t]*\r?\n?', '')
# stray leftover comment line
$t = [regex]::Replace($t, '(?m)^.*// then in Ready$$$$: if $$now < reacquireAt$$ return false;.*\r?\n?', '')

# 2. Add the supporting members to Gate (idempotent).
if ($t.Contains('std::uint64_t target = 0, since = 0, jitterMs = 0;') -and -not $t.Contains('reacquireAt')) {
    $t = $t.Replace('std::uint64_t target = 0, since = 0, jitterMs = 0;',
        "std::uint64_t target = 0, since = 0, jitterMs = 0, reacquireAt = 0;`r`n        Rng reacquireRng{ 0xD1CEB0BAull };")
    Write-Host '[OK] Gate members added (reacquireAt + reacquireRng)'
}

# 3. Insert OnTargetLost inside Gate, just before Ready (idempotent).
if (-not $t.Contains('void OnTargetLost')) {
    $t = $t.Replace('bool Ready(std::uint64_t identity, std::uint64_t now, int delayMs) {',
        "// Brief human re-acquisition pause after the locked target is lost.`r`n        void OnTargetLost(std::uint64_t now) {`r`n            ClearTarget();`r`n            reacquireAt = now + 90 + (reacquireRng.Next() % 180); // 90-270 ms`r`n        }`r`n`r`n        bool Ready(std::uint64_t identity, std::uint64_t now, int delayMs) {")
    Write-Host '[OK] OnTargetLost inserted into Gate'
}

# 4. Cooldown guard at the top of Ready (idempotent).
if (-not $t.Contains('if (now < reacquireAt) return false;')) {
    $t = $t.Replace('if (!identity) { ClearTarget(); return false; }',
        "if (!identity) { ClearTarget(); return false; }`r`n            if (now < reacquireAt) return false;")
    Write-Host '[OK] Ready cooldown guard added'
}

if ($t -ne $orig) { [IO.File]::WriteAllText((Resolve-Path $aimCore), $t); Write-Host 'AimCore.hpp written' }
else { Write-Host 'no changes needed (already fixed)' }

if (-not ([regex]::IsMatch($t, '(?s)void OnTargetLost$$std::uint64_t now$$ \{[^{}]*$$rng\.Next$$$$'))) {
    Write-Host 'verify: no stray old snippet remains' -ForegroundColor Green
}

if ($runShip) {
    $ship = 'C:\Users\Owner\Documents\Cheating\Arctic-Loader\tools\ship2.ps1'
    if (Test-Path $ship) {
        Write-Host ''
        Write-Host '--- building via ship2.ps1 ---'
        Push-Location (Split-Path $ship)
        try { & $ship } finally { Pop-Location }
    } else {
        Write-Host 'ship2.ps1 not found; building with cmake instead'
        cmake --build build --config Release 2>&1 | Select-Object -Last 30
    }
}
