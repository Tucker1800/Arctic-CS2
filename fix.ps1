$ErrorActionPreference = 'Stop'
$root  = 'C:\Users\Owner\Documents\Cheating\Arctic-CS2'
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$dll   = "$root\src\runtime\DllMain.cpp"
$drv   = "$root\src\driver\ArcticMapper.c"
$cm    = "$root\CMakeLists.txt"

foreach ($f in @($dll, $drv, $cm)) {
    if (Test-Path $f) { Copy-Item $f "$f.$stamp.bak" -Force }
    else { Write-Host "MISSING $f" -ForegroundColor Red }
}

function Sub([string]$text, [string]$pat, [string]$rep, [string]$label) {
    $n = [regex]::Matches($text, $pat).Count
    if ($n -eq 0) { Write-Host "MISS  $label" -ForegroundColor Yellow }
    else          { Write-Host "ok    $label ($n)" -ForegroundColor Green }
    [regex]::Replace($text, $pat, $rep)
}

$t = [IO.File]::ReadAllText($dll)

$t = Sub $t '(?m)^\s*BOOL WINAPI _CRT_INIT\([^\)]*\);\r?\n' '' 'drop _CRT_INIT declaration'
$t = Sub $t 'extern "C" __declspec\(dllexport\) DWORD WINAPI ArcticShim\(HMODULE module, DWORD reason, LPVOID reserved\) \{' 'extern "C" BOOL WINAPI DllMain(HMODULE module, DWORD reason, LPVOID reserved) {' 'rename ArcticShim to DllMain'
$t = Sub $t '(?m)^\s*_CRT_INIT\(module, DLL_PROCESS_DETACH, reserved\);\r?\n' '' 'drop detach _CRT_INIT'
$t = Sub $t '\s*if \(!_CRT_INIT\(module, DLL_PROCESS_ATTACH, reserved\)\) \{\r?\n\s*LogEarly\("shim: _CRT_INIT failed"\);\r?\n\s*return FALSE;\r?\n\s*\}\r?\n\s*LogEarly\("shim: crt ok"\);\r?\n' "`r`n    " 'drop attach _CRT_INIT'

$newEntry = @'
static BOOL ArcticEntry(HMODULE module, DWORD reason) {
    const auto dos = (const IMAGE_DOS_HEADER *)module;
    if (!dos || dos->e_magic != IMAGE_DOS_SIGNATURE) return FALSE;
    const auto nt = (const IMAGE_NT_HEADERS *)((const BYTE *)module + dos->e_lfanew);
    if (!nt || nt->Signature != IMAGE_NT_SIGNATURE) return FALSE;
    const DWORD rva = nt->OptionalHeader.AddressOfEntryPoint;
    if (!rva || rva >= nt->OptionalHeader.SizeOfImage) return FALSE;
    using PFN = BOOL (WINAPI *)(HMODULE, DWORD, LPVOID);
    return ((PFN)((const BYTE *)module + rva))(module, reason, nullptr);
}

extern "C" __declspec(dllexport) DWORD WINAPI ArcticInit(HMODULE module) {
    return ArcticEntry(module, DLL_PROCESS_ATTACH) ? TRUE : FALSE;
}

extern "C" __declspec(dllexport) DWORD WINAPI ArcticDetach(HMODULE module) {
    return ArcticEntry(module, DLL_PROCESS_DETACH) ? TRUE : FALSE;
}
'@

$t = Sub $t '(?s)extern "C" __declspec\(dllexport\) DWORD WINAPI ArcticInit\(HMODULE module\) \{\r?\n\s*return ArcticShim\(module, DLL_PROCESS_ATTACH, nullptr\);\r?\n\}\s*$' $newEntry 'replace ArcticInit with entry-point forwarder'

if ($t -match 'ArcticShim') { Write-Host 'NOTE  ArcticShim still referenced in DllMain.cpp' -ForegroundColor Yellow }
[IO.File]::WriteAllText($dll, $t)

$c = [IO.File]::ReadAllText($cm)
$c = Sub $c '(?i)\s*/ENTRY:ArcticShim' '' 'cmake: drop /ENTRY'
$c = Sub $c '(?i)\s*-entry:ArcticShim' '' 'cmake: drop -entry'
[IO.File]::WriteAllText($cm, $c)

$d = [IO.File]::ReadAllText($drv)

$waitBlock = @'
    if (NT_SUCCESS(status))
    {
        status = CallExport(process, (PVOID)base, "ArcticWaitIdle", 15000);
        if (status == STATUS_PROCEDURE_NOT_FOUND)
            status = STATUS_SUCCESS;
    }
'@

$withDetach = @'
    if (NT_SUCCESS(status))
    {
        status = CallExport(process, (PVOID)base, "ArcticWaitIdle", 15000);
        if (status == STATUS_PROCEDURE_NOT_FOUND)
            status = STATUS_SUCCESS;
    }

    if (NT_SUCCESS(status))
    {
        status = CallExport(process, (PVOID)base, "ArcticDetach", 15000);
        if (status == STATUS_PROCEDURE_NOT_FOUND)
            status = STATUS_SUCCESS;
    }

    if (NT_SUCCESS(status))
    {
        LARGE_INTEGER delay;
        delay.QuadPart = -2000 * 10000LL;
        KeDelayExecutionThread(KernelMode, FALSE, &delay);
    }
'@

$d = Sub $d ([regex]::Escape($waitBlock)) $withDetach 'driver: detach call and delay'

$table = @'
static const struct { const char *from; const char *to; } gApisetRedirects[] = {
    { "ext-ms-win-gdi-desktop-l1-1-0.dll", "gdi32full.dll" },
    { "SHUNIMPL.dll",                      "shcore.dll"    },
};

'@

$d = Sub $d 'static NTSTATUS ResolveImports\(' ($table + 'static NTSTATUS ResolveImports(') 'driver: apiset redirect table'

$loop = @'
        for (ULONG r = 0; r < RTL_NUMBER_OF(gApisetRedirects); ++r)
        {
            if (_stricmp(moduleName, gApisetRedirects[r].from) == 0)
            {
                moduleName = gApisetRedirects[r].to;
                break;
            }
        }

'@

$d = Sub $d '        if \(!module\)\r?\n        \{\r?\n            module = FindModuleByBaseDllName\(peb, moduleName\);' ($loop + '        if (!module)' + "`r`n        {`r`n            module = FindModuleByBaseDllName(peb, moduleName);") 'driver: apply redirect before lookup'
[IO.File]::WriteAllText($drv, $d)

Write-Host "`nbackups use suffix .$stamp.bak" -ForegroundColor Cyan
git -C $root diff --stat