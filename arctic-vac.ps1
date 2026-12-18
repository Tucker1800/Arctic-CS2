# VAC hardening pass 1: DLL-side PE header wipe + loader discovery.
$ErrorActionPreference = 'Continue'
$runShip = $true

if (-not (Test-Path .\.git)) { Write-Host 'run from the repo root' -ForegroundColor Red; return }
git add -A 2>&1 | Out-Null
git commit -m 'backup before VAC hardening' --quiet 2>&1 | Out-Null
if ($LASTEXITCODE -eq 0) { Write-Host 'backup commit created' } else { Write-Host 'no changes to commit' }

# ---------------- discovery ----------------
Write-Host ''
Write-Host '=== loader structure ==='
$ldr = 'C:\Users\Owner\Documents\Cheating\Arctic-Loader'
if (Test-Path $ldr) {
    Get-ChildItem $ldr -Recurse -Include *.cpp,*.h,*.hpp,*.cs -File | ForEach-Object { Write-Host "  $($_.FullName)" }
    Write-Host ''
    Write-Host '=== injection primitives used by loader ==='
    Get-ChildItem $ldr -Recurse -Include *.cpp,*.h,*.hpp,*.cs -File | ForEach-Object {
        Select-String -Path $_.FullName -Pattern 'ManualMap|LoadLibrary|CreateRemoteThread|NtCreateThreadEx|SetThreadContext|VirtualAllocEx|WriteProcessMemory|QueueUserAPC|PAGE_EXECUTE_READWRITE|hijack' |
            ForEach-Object { Write-Host "  $($_.Filename):$($_.LineNumber): $($_.Line.Trim())" }
    }
} else { Write-Host '  loader folder not found at expected path' }

Write-Host ''
Write-Host '=== DllMain / entry point in DLL source ==='
$src = Get-ChildItem -Path . -Recurse -Include *.cpp,*.hpp -File | Where-Object { $_.FullName -notmatch 'third_party|build|extern|deps|_patch|_backup' }
$entryHits = @($src | Select-String -Pattern 'DllMain|DLL_PROCESS_ATTACH')
$entryHits | ForEach-Object { Write-Host "  $($_.Filename):$($_.LineNumber): $($_.Line.Trim())" }

# ---------------- DLL-side header wipe ----------------
$target = $null
foreach ($h in $entryHits) {
    if ($h.Line -match 'DllMain') { $target = $h.Path; break }
}

if (-not $target) {
    Write-Host ''
    Write-Host 'no DllMain found - paste the entry hits above back to me' -ForegroundColor Yellow
} else {
    Write-Host ''
    Write-Host "patching DllMain in: $target"
    $t = [IO.File]::ReadAllText($target)

    if ($t.Contains('ArcticWipeHeaders')) {
        Write-Host 'wipe already present - skipping'
    } else {
        $wipeFn = @'
// VAC hardening: if this module was manually mapped (absent from the PEB
// module list), erase the PE header page. The mapper resolves imports and
// relocations before invoking the entry point, so the headers are pure
// detection surface afterwards. No-op under LoadLibrary-based injection.
static void ArcticWipeHeaders() {
    HMODULE self = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&ArcticWipeHeaders), &self))
        return; // registered module: LoadLibrary path, keep headers.
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(reinterpret_cast<LPCVOID>(&ArcticWipeHeaders), &mbi, sizeof(mbi)))
        return;
    if (mbi.Type != MEM_PRIVATE) // manual maps live in private allocations
        return;
    DWORD old = 0;
    if (VirtualProtect(mbi.AllocationBase, 0x1000, PAGE_READWRITE, &old)) {
        ZeroMemory(mbi.AllocationBase, 0x1000);
        VirtualProtect(mbi.AllocationBase, 0x1000, old, &old);
    }
}

'@
        $dm = [regex]::Match($t, '(?s)(BOOL\s*(?:WINAPI\s*)?\w*DllMain\s*$$[^)]*$$\s*\{)')
        if (-not $dm.Success) { Write-Host 'DllMain signature not matched - no changes written' -ForegroundColor Yellow }
        else {
            $t = $t.Insert($dm.Index, $wipeFn)
            $call = '    ArcticWipeHeaders(); // VAC: erase headers if manually mapped'
            $anchors = @(
                @{ old='return TRUE;'; new="$call`r`n    return TRUE;" },
                @{ old='return true;';  new="$call`r`n    return true;" }
            )
            $placed = $false
            foreach ($a in $anchors) {
                $idx = $t.IndexOf($a.old, $dm.Index + $wipeFn.Length)
                if ($idx -ge 0) { $t = $t.Remove($idx, $a.old.Length).Insert($idx, $a.new); $placed = $true; break }
            }
            if ($placed) {
                [IO.File]::WriteAllText($target, $t)
                Write-Host '[OK] ArcticWipeHeaders added and called from DllMain' -ForegroundColor Green
            } else {
                [IO.File]::WriteAllText($target, $t)
                Write-Host 'function inserted but call NOT added - add "ArcticWipeHeaders();" before DllMain returns' -ForegroundColor Yellow
            }
        }
    }
}

if ($runShip) {
    $ship = 'C:\Users\Owner\Documents\Cheating\Arctic-Loader\tools\ship2.ps1'
    if (Test-Path $ship) {
        Write-Host ''
        Write-Host '--- building via ship2.ps1 ---'
        Push-Location (Split-Path $ship)
        try { & $ship } finally { Pop-Location }
    } else { Write-Host 'ship2.ps1 not found; build manually' }
}