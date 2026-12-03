#requires -Version 5.1
[CmdletBinding()]
param(
    [string]$Root = 'C:\Users\Owner\Documents\Cheating\Arctic-CS2',
    [switch]$Apply
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $Root

$hmh = 'src\runtime\HookMemory.h'
$hmc = 'src\runtime\HookMemory.cpp'
$shim = 'src\runtime\DllMain.cpp'
$ldr = 'src\loader\loader.cpp'
foreach ($f in @($hmh, $hmc, $shim, $ldr)) {
    if (-not (Test-Path -LiteralPath $f)) { throw "missing file: $f" }
}

function Read-Norm([string]$p) { ([IO.File]::ReadAllText($p)) -replace "`r`n", "`n" }
function Save-Norm([string]$p, [string]$t) {
    $bak = "$p.bak-" + (Get-Date -Format 'yyyyMMdd-HHmmss')
    Copy-Item -LiteralPath $p -Destination $bak -Force
    [IO.File]::WriteAllText($p, ($t -replace "`n", "`r`n"), (New-Object System.Text.UTF8Encoding($false)))
    Write-Host "  wrote $p  (backup: $bak)" -ForegroundColor DarkGray
}
function Sub([string]$text, [string]$file, [string]$from, [string]$to) {
    $from = $from -replace "`r`n", "`n"
    $to = $to -replace "`r`n", "`n"
    $n = ([regex]::Matches($text, [regex]::Escape($from))).Count
    if ($n -eq 0) { throw "anchor not found in ${file}:`n---`n$from`n---" }
    if ($n -gt 1) { Write-Warning "$n matches in ${file}; replacing all" }
    $text.Replace($from, $to)
}

$t = Read-Norm $hmh
$t = Sub $t $hmh '    int   ArcticHookPoolReserve(void* imageBase);' @'
    int   ArcticHookPoolReserve(void* imageBase, unsigned long imageSize);
'@
if ($Apply) { Save-Norm $hmh $t } else { Write-Host "dry: $hmh ok" }

$t = Read-Norm $hmc
$t = Sub $t $hmc 'int ArcticHookPoolReserve(void* imageBase) {' @'
int ArcticHookPoolReserve(void* imageBase, unsigned long imageSize) {
'@
$t = Sub $t $hmc 'const DWORD size = ImageSize(imageBase);' @'
const DWORD size = imageSize ? imageSize : ImageSize(imageBase);
'@
if ($Apply) { Save-Norm $hmc $t } else { Write-Host "dry: $hmc ok" }

$t = Read-Norm $shim
$t = Sub $t $shim '    ULONG_PTR gEntryPoint = 0;' @'
    ULONG_PTR gEntryPoint = 0;
    ULONG     gImageSize = 0;
'@
$t = Sub $t $shim @'
    gEntryPoint = reinterpret_cast<const IMAGE_NT_HEADERS64*>(
        reinterpret_cast<const BYTE*>(self) +
        reinterpret_cast<const IMAGE_DOS_HEADER*>(self)->e_lfanew)->OptionalHeader.AddressOfEntryPoint;
'@ @'
    {
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(
            reinterpret_cast<const BYTE*>(self) +
            reinterpret_cast<const IMAGE_DOS_HEADER*>(self)->e_lfanew);
        gEntryPoint = nt->OptionalHeader.AddressOfEntryPoint;
        gImageSize = nt->OptionalHeader.SizeOfImage;
    }
'@
$t = Sub $t $shim 'if (!ArcticHookPoolReserve(self))' 'if (!ArcticHookPoolReserve(self, gImageSize))'
$t = Sub $t $shim @'
        Log("shim: base invalid, aborting\r\n");
        CloseLog();
        return FALSE;
'@ @'
        Log("shim: base invalid, aborting\r\n");
        CloseLog();
        gAttached = false;
        return FALSE;
'@
$t = Sub $t $shim @'
        Log("shim: foreign host, unloading\r\n");
        CloseLog();
        return FALSE;
'@ @'
        Log("shim: foreign host, unloading\r\n");
        CloseLog();
        gAttached = false;
        return FALSE;
'@
$t = Sub $t $shim 'if (!thread) { CloseLog(); return FALSE; }' 'if (!thread) { CloseLog(); gAttached = false; return FALSE; }'
$t = Sub $t $shim @'
    return ArcticEntry(module, DLL_PROCESS_ATTACH) ? TRUE : FALSE;
'@ @'
    return ArcticEntry(module, DLL_PROCESS_ATTACH) ? TRUE : 0xC0000001u;
'@
$t = Sub $t $shim @'
    return ArcticEntry(module, DLL_PROCESS_DETACH) ? TRUE : FALSE;
'@ @'
    return ArcticEntry(module, DLL_PROCESS_DETACH) ? TRUE : 0xC0000001u;
'@
if ($Apply) { Save-Norm $shim $t } else { Write-Host "dry: $shim ok" }

$t = Read-Norm $ldr
$t = Sub $t $ldr '    if (resp.Status < 0) return 7;' @'
    if (resp.Status != 0) return 7;
    if (!resp.Base) { wprintf(L"map returned no base\n"); return 7; }
'@
$t = Sub $t $ldr '    if (argc < 3)' '    if (argc < 2)'
$t = Sub $t $ldr @'
int wmain(int argc, wchar_t** argv)
{
'@ @'
static int DoUnload(HANDLE dev)
{
    ARCTIC_MAP_RESPONSE resp;
    memset(&resp, 0, sizeof(resp));

    DWORD returned = 0;
    BOOL ok = DeviceIoControl(dev, IOCTL_ARCTIC_UNLOAD, NULL, 0,
        &resp, sizeof(resp), &returned, NULL);
    wprintf(L"unload ntstatus 0x%08X ioctl=%d gle=%lu\n",
        (unsigned)resp.Status, ok, GetLastError());
    if (resp.Status) return 7;
    return 0;
}

int wmain(int argc, wchar_t** argv)
{
'@
$t = Sub $t $ldr '        wprintf(L"       %s --unmap <pid> <base-hex>\n", argv[0]);' @'
        wprintf(L"       %s --unmap <pid> <base-hex>\n", argv[0]);
        wprintf(L"       %s --unload\n", argv[0]);
'@
$t = Sub $t $ldr @'
    int rc = (argc >= 4 && !_wcsicmp(argv[1], L"--unmap"))
        ? DoUnmap(dev, argv[2], argv[3])
        : DoMap(dev, argv[1], argv[2]);
'@ @'
    int rc;
    if (!_wcsicmp(argv[1], L"--unload"))
        rc = DoUnload(dev);
    else if (argc >= 4 && !_wcsicmp(argv[1], L"--unmap"))
        rc = DoUnmap(dev, argv[2], argv[3]);
    else if (argc >= 3)
        rc = DoMap(dev, argv[1], argv[2]);
    else
        rc = 1;
'@
if ($Apply) { Save-Norm $ldr $t } else { Write-Host "dry: $ldr ok" }

if (-not $Apply) {
    Write-Host ""
    Write-Host "all anchors matched - rerun with -Apply." -ForegroundColor Yellow
    exit 0
}

$failed = $false
function Check([string]$file, [string]$needle, [string]$label) {
    if ((Get-Content -LiteralPath $file -Raw).Contains($needle)) {
        Write-Host "  PASS  $label" -ForegroundColor Green
    } else { Write-Host "  FAIL  $label" -ForegroundColor Red; $script:failed = $true }
}
Write-Host ""
Check $hmh 'unsigned long imageSize' 'header signature'
Check $hmc 'imageSize ? imageSize : ImageSize' 'size passed through'
Check $shim 'ArcticHookPoolReserve(self, gImageSize)' 'reserve call'
Check $shim 'gImageSize = nt->OptionalHeader.SizeOfImage;' 'size cached'
Check $shim '0xC0000001u' 'failure codes'
Check $ldr '--unload' 'unload verb'
Check $ldr 'resp.Status != 0' 'status check'
if ($failed) { Write-Host "SELF-CHECK FAILED" -ForegroundColor Red; exit 1 }
Write-Host ""
if ($Apply) { Write-Host "applied, self-check clean." -ForegroundColor Green }
else { Write-Host "dry clean - rerun with -Apply." -ForegroundColor Yellow }