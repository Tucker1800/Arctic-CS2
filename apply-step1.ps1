#requires -Version 5.1
[CmdletBinding()]
param(
    [string]$Root = 'C:\Users\Owner\Documents\Cheating\Arctic-CS2',
    [switch]$Apply
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $Root

# ---- resolve the driver source: exactly one .c under src\driver -------------
$drvFiles = @(Get-ChildItem -LiteralPath 'src\driver' -Filter *.c -File -ErrorAction SilentlyContinue)
if ($drvFiles.Count -ne 1) {
    throw "expected exactly one .c in src\driver, found $($drvFiles.Count). Adjust the script."
}
$drv = $drvFiles[0].FullName.Substring((Get-Location).Path.Length + 1)

$hdr = 'src\driver\ArcticMapper.h'
$hmh = 'src\runtime\HookMemory.h'
$hmc = 'src\runtime\HookMemory.cpp'
$shim = 'src\runtime\DllMain.cpp'
$ldr = 'src\loader\loader.cpp'

foreach ($f in @($hdr, $drv, $hmh, $hmc, $shim, $ldr)) {
    if (-not (Test-Path -LiteralPath $f)) { throw "missing file: $f" }
}
Write-Host "driver source: $drv" -ForegroundColor Cyan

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

# ============================================================================
# header
# ============================================================================
$t = Read-Norm $hdr
$t = Sub $t $hdr @'
#define IOCTL_ARCTIC_UNMAP  ARCTIC_IOCTL(0x801)
'@ @'
#define IOCTL_ARCTIC_UNMAP  ARCTIC_IOCTL(0x801)
#define IOCTL_ARCTIC_UNLOAD ARCTIC_IOCTL(0x802)
'@
$t = Sub $t $hdr @'
#define ARCTIC_SERVICE_KEY_NAME \
    L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\ArcticMapper"
'@ @'
#define ARCTIC_SERVICE_KEY_NAME \
    L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\ArcticMapper"
// Volatile fallback for when the service key cannot be created (kdmapper never
// creates one). Only exists for the current boot.
#define ARCTIC_FALLBACK_KEY_NAME \
    L"\\Registry\\Machine\\System\\CurrentControlSet\\Control\\ArcticMapper"
'@
if ($Apply) { Save-Norm $hdr $t } else { Write-Host "dry: $hdr ok" }

# ============================================================================
# driver: globals, forward decl, Report, takeover, teardown, IOCTL, CallExport
# ============================================================================
$t = Read-Norm $drv
$t = Sub $t $drv @'
static PDEVICE_OBJECT gDevice;
'@ @'
static PDEVICE_OBJECT gDevice;
static PFILE_OBJECT   gDeviceFile;
'@
$t = Sub $t $drv @'
static BOOLEAN HasLiveView(ULONG processId);
static PVOID LookupPebOf(ULONG processId);
'@ @'
static BOOLEAN HasLiveView(ULONG processId);
static PVOID LookupPebOf(ULONG processId);
static VOID ArcticTeardown(VOID);
'@
$t = Sub $t $drv @'
static VOID Report(PCUNICODE_STRING keyPath, ULONG step, NTSTATUS status)
{
    HANDLE key;
'@ @'
static NTSTATUS OpenReportKey(PCUNICODE_STRING keyPath)
{
    OBJECT_ATTRIBUTES attributes;
    NTSTATUS status;

    InitializeObjectAttributes(&attributes, (PUNICODE_STRING)keyPath,
        OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    status = ZwCreateKey(&gReportKey, KEY_SET_VALUE, &attributes, 0, NULL,
        REG_OPTION_NON_VOLATILE, NULL);
    if (NT_SUCCESS(status)) return status;

    // kdmapper never creates the service key. If the Services hive will not take a
    // create either, fall back to a volatile key that only exists for this boot.
    {
        UNICODE_STRING fallback;
        RtlInitUnicodeString(&fallback, ARCTIC_FALLBACK_KEY_NAME);
        InitializeObjectAttributes(&attributes, &fallback,
            OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
        status = ZwCreateKey(&gReportKey, KEY_SET_VALUE, &attributes, 0, NULL,
            REG_OPTION_VOLATILE, NULL);
    }
    if (!NT_SUCCESS(status)) gReportKey = NULL;
    return status;
}

static VOID Report(PCUNICODE_STRING keyPath, ULONG step, NTSTATUS status)
{
    HANDLE key;
'@
$t = Sub $t $drv @'
    if (!gReportKey && !gReportTried)
    {
        gReportTried = TRUE;
        InitializeObjectAttributes(&attributes, (PUNICODE_STRING)keyPath,
            OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
        if (!NT_SUCCESS(ZwOpenKey(&gReportKey, KEY_SET_VALUE, &attributes)))
            gReportKey = NULL;
    }
'@ @'
    if (!gReportKey && !gReportTried)
    {
        NTSTATUS keyStatus;
        gReportTried = TRUE;
        keyStatus = OpenReportKey(keyPath);
        DbgPrint("ArcticMapper: report key status 0x%08X\n", keyStatus);
    }
'@
$t = Sub $t $drv @'
    Report(registryPath, 3, status);
    if (!NT_SUCCESS(status)) return status;

    gDevice->Flags |= DO_BUFFERED_IO;
    gDevice->Flags &= ~DO_DEVICE_INITIALIZING;

    Report(registryPath, 4, 0);
    status = IoCreateSymbolicLink(&symlinkName, &deviceName);
    Report(registryPath, 5, status);
'@ @'
    Report(registryPath, 3, status);

    if (status == STATUS_OBJECT_NAME_COLLISION)
    {
        // A previous load was never torn down. Take the live device over instead of
        // failing, so a rebuild does not need a reboot.
        PFILE_OBJECT fileObject = NULL;
        PDEVICE_OBJECT existing = NULL;

        status = IoGetDeviceObjectPointer(&deviceName, FILE_ALL_ACCESS, &fileObject, &existing);
        Report(registryPath, 30, status);
        if (!NT_SUCCESS(status)) return status;

        gDeviceFile = fileObject;
        gDevice = existing;
        gDevice->DriverObject = driver;   // dispatch must reach this image, not the old one
        status = STATUS_SUCCESS;
    }
    else if (!NT_SUCCESS(status))
    {
        return status;
    }

    gDevice->Flags |= DO_BUFFERED_IO;
    gDevice->Flags &= ~DO_DEVICE_INITIALIZING;

    Report(registryPath, 4, 0);
    status = IoCreateSymbolicLink(&symlinkName, &deviceName);
    if (status == STATUS_OBJECT_NAME_COLLISION) status = STATUS_SUCCESS;
    Report(registryPath, 5, status);
'@
$t = Sub $t $drv @'
static VOID DriverUnload(PDRIVER_OBJECT driver)
{
    UNICODE_STRING name;
    UNREFERENCED_PARAMETER(driver);
'@ @'
static VOID ArcticTeardown(VOID)
{
    UNICODE_STRING name;

    if (!gDevice) return;
'@
$t = Sub $t $drv @'
    if (gDevice) IoDeleteDevice(gDevice);
'@ @'
    if (gDeviceFile) { ObDereferenceObject(gDeviceFile); gDeviceFile = NULL; }
    if (gDevice) { IoDeleteDevice(gDevice); gDevice = NULL; }
'@
$t = Sub $t $drv @'
        gServiceKey.MaximumLength = 0;
    }
}
'@ @'
        gServiceKey.MaximumLength = 0;
    }
}

static VOID DriverUnload(PDRIVER_OBJECT driver)
{
    UNREFERENCED_PARAMETER(driver);
    ArcticTeardown();
}
'@
$t = Sub $t $drv @'
    default:
        break;
    }
'@ @'
    case IOCTL_ARCTIC_UNLOAD:
    {
        ARCTIC_MAP_RESPONSE response = { 0 };

        if (outputLength < sizeof(response))
        {
            status = STATUS_BUFFER_TOO_SMALL;
            break;
        }

        ArcticTeardown();
        RtlCopyMemory(input, &response, sizeof(response));
        information = sizeof(response);
        status = STATUS_SUCCESS;
        break;
    }

    default:
        break;
    }
'@
$t = Sub $t $drv @'
        if (HasLiveView(request->ProcessId))
        {
            status = STATUS_ALREADY_COMMITTED;
            information = 0;
            break;
        }
'@ @'
        if (HasLiveView(request->ProcessId))
        {
            // Severity 3, so the IRP fails. The response has to be written anyway or
            // the client sees a zeroed Status and cannot tell this from success.
            response.Status = STATUS_ALREADY_COMMITTED;
            RtlCopyMemory(input, &response, sizeof(response));
            information = sizeof(response);
            status = STATUS_ALREADY_COMMITTED;
            break;
        }
'@
$t = Sub $t $drv @'
    timeout.QuadPart = -10000LL * timeoutMs;
    status = ZwWaitForSingleObject(thread, TRUE, &timeout);

    // A thread that ran to completion still reports success from the wait, so the
    // exit status is what distinguishes a clean return from a faulted or failed one.
    if (NT_SUCCESS(status))
    {
        ARCTIC_THREAD_BASIC_INFORMATION info;
        ULONG got = 0;
        NTSTATUS queried = ZwQueryInformationThread(thread, ThreadBasicInformation,
            &info, sizeof(info), &got);
        if (NT_SUCCESS(queried))
        {
            const ULONG code = (ULONG)info.ExitStatus;
            status = (code >= 0xC0000000UL && code < 0xD0000000UL) ? info.ExitStatus : STATUS_SUCCESS;
        }
    }

    ZwClose(thread);

    // A timeout means the worker is still inside the image, so the caller must not
    // unmap yet.
    return status;
'@ @'
    timeout.QuadPart = -10000LL * timeoutMs;

    // Not alertable: a kernel APC during an alertable wait returns STATUS_KERNEL_APC,
    // severity 3, which reads as a failed map.
    status = ZwWaitForSingleObject(thread, FALSE, &timeout);

    // STATUS_TIMEOUT is severity 0, so NT_SUCCESS is true and the ExitStatus query
    // below would return STATUS_PENDING - also severity 0 - and the caller would unmap
    // under a live worker. Report the timeout directly instead.
    if (status == STATUS_TIMEOUT || !NT_SUCCESS(status))
    {
        ZwClose(thread);
        return status;
    }

    // A thread that ran to completion still reports success from the wait, so the
    // exit status is what distinguishes a clean return from a faulted or failed one.
    {
        ARCTIC_THREAD_BASIC_INFORMATION info;
        ULONG got = 0;
        NTSTATUS queried = ZwQueryInformationThread(thread, ThreadBasicInformation,
            &info, sizeof(info), &got);

        if (NT_SUCCESS(queried))
        {
            const ULONG code = (ULONG)info.ExitStatus;
            status = (code >= 0xC0000000UL && code < 0xD0000000UL) ? info.ExitStatus : STATUS_SUCCESS;
        }
        else
        {
            status = queried;   // unknown is not success
        }
    }

    ZwClose(thread);
    return status;
'@
if ($Apply) { Save-Norm $drv $t } else { Write-Host "dry: $drv ok" }

# ============================================================================
# HookMemory
# ============================================================================
$t = Read-Norm $hmh
$t = Sub $t $hmh @'
    // Reserve the pool immediately after the image. Reads SizeOfImage itself.
    // Returns 1 on success. Idempotent.
    int   ArcticHookPoolReserve(void* imageBase);
'@ @'
    // Reserve the pool immediately after the image, imageSize bytes past its base.
    // The size is passed in because the caller may have erased the headers by now;
    // a zero falls back to reading SizeOfImage.
    // Returns 1 on success. Idempotent.
    int   ArcticHookPoolReserve(void* imageBase, unsigned long imageSize);
'@
if ($Apply) { Save-Norm $hmh $t } else { Write-Host "dry: $hmh ok" }

$t = Read-Norm $hmc
$t = Sub $t $hmc @'
int ArcticHookPoolReserve(void* imageBase) {
    Lock();
    if (gBase) { Unlock(); return 1; }
    if (!imageBase) { Unlock(); return 0; }

    const DWORD size = ImageSize(imageBase);
    if (!size) { Unlock(); return 0; }
'@ @'
int ArcticHookPoolReserve(void* imageBase, unsigned long imageSize) {
    Lock();
    if (gBase) { Unlock(); return 1; }
    if (!imageBase) { Unlock(); return 0; }

    // Passed in by the caller: the manual path erases the headers before this runs,
    // so ImageSize() would return 0. The fallback covers any older caller.
    const DWORD size = imageSize ? imageSize : ImageSize(imageBase);
    if (!size) { Unlock(); return 0; }
'@
if ($Apply) { Save-Norm $hmc $t } else { Write-Host "dry: $hmc ok" }

# ============================================================================
# shim
# ============================================================================
$t = Read-Norm $shim
$t = Sub $t $shim @'
    ULONG_PTR gEntryPoint = 0;
'@ @'
    ULONG_PTR gEntryPoint = 0;
    ULONG     gImageSize = 0;   // cached before the headers go away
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
$t = Sub $t $shim @'
    if (!ArcticHookPoolReserve(self)) Log("shim: hook pool reserve failed\r\n");
'@ @'
    if (!ArcticHookPoolReserve(self, gImageSize)) Log("shim: hook pool reserve failed\r\n");
'@
$t = Sub $t $shim @'
    if (!ValidateBase(self)) {
        LogEarly("shim: validate failed");
        Log("shim: base invalid, aborting\r\n");
        CloseLog();
        return FALSE;
    }
'@ @'
    if (!ValidateBase(self)) {
        LogEarly("shim: validate failed");
        Log("shim: base invalid, aborting\r\n");
        CloseLog();
        gAttached = false;
        return FALSE;
    }
'@
$t = Sub $t $shim @'
    if (!IsHostProcess()) {
        Log("shim: foreign host, unloading\r\n");
        CloseLog();
        return FALSE;
    }
'@ @'
    if (!IsHostProcess()) {
        Log("shim: foreign host, unloading\r\n");
        CloseLog();
        gAttached = false;
        return FALSE;
    }
'@
$t = Sub $t $shim @'
    if (!thread) { CloseLog(); return FALSE; }
'@ @'
    if (!thread) { CloseLog(); gAttached = false; return FALSE; }
'@
$t = Sub $t $shim @'
extern "C" __declspec(dllexport) DWORD WINAPI ArcticInit(HMODULE module) {
    return ArcticEntry(module, DLL_PROCESS_ATTACH) ? TRUE : FALSE;
}

extern "C" __declspec(dllexport) DWORD WINAPI ArcticDetach(HMODULE module) {
    return ArcticEntry(module, DLL_PROCESS_DETACH) ? TRUE : FALSE;
}
'@ @'
// NTSTATUS-shaped: TRUE on success, a hard error on failure. FALSE is 0, which is a
// valid NTSTATUS and reads as success, so it cannot carry a failure.
extern "C" __declspec(dllexport) DWORD WINAPI ArcticInit(HMODULE module) {
    return ArcticEntry(module, DLL_PROCESS_ATTACH) ? TRUE : 0xC0000001u;
}

extern "C" __declspec(dllexport) DWORD WINAPI ArcticDetach(HMODULE module) {
    return ArcticEntry(module, DLL_PROCESS_DETACH) ? TRUE : 0xC0000001u;
}
'@
if ($Apply) { Save-Norm $shim $t } else { Write-Host "dry: $shim ok" }

# ============================================================================
# loader
# ============================================================================
$t = Read-Norm $ldr
$t = Sub $t $ldr @'
    if (resp.Status < 0) return 7;
    if (!ok) return 6;
    wprintf(L"mapped ok\n");
'@ @'
    // != 0, not < 0: STATUS_TIMEOUT and STATUS_ALREADY_COMMITTED are both severity 0
    // and would otherwise pass as success with a live worker or no base.
    if (resp.Status != 0) return 7;
    if (!resp.Base) { wprintf(L"map returned no base\n"); return 7; }
    if (!ok) return 6;
    wprintf(L"mapped ok\n");
'@
$t = Sub $t $ldr @'
int wmain(int argc, wchar_t** argv)
{
    if (argc < 3)
    {
        wprintf(L"usage: %s <dll> <exe|pid>\n", argv[0]);
        wprintf(L"       %s --unmap <pid> <base-hex>\n", argv[0]);
        return 1;
    }

    HANDLE dev = OpenDevice();
    if (dev == INVALID_HANDLE_VALUE)
    {
        wprintf(L"open \\\\.\\ArcticMapper failed: %lu\n", GetLastError());
        return 2;
    }

    int rc = (argc >= 4 && !_wcsicmp(argv[1], L"--unmap"))
        ? DoUnmap(dev, argv[2], argv[3])
        : DoMap(dev, argv[1], argv[2]);

    CloseHandle(dev);
    return rc;
}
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

    // The status, not ok: a failed teardown still completes the IRP.
    if (resp.Status) return 7;
    return 0;
}

int wmain(int argc, wchar_t** argv)
{
    if (argc < 2)
    {
        wprintf(L"usage: %s <dll> <exe|pid>\n", argv[0]);
        wprintf(L"       %s --unmap <pid> <base-hex>\n", argv[0]);
        wprintf(L"       %s --unload\n", argv[0]);
        return 1;
    }

    HANDLE dev = OpenDevice();
    if (dev == INVALID_HANDLE_VALUE)
    {
        wprintf(L"open \\\\.\\ArcticMapper failed: %lu\n", GetLastError());
        return 2;
    }

    int rc;
    if (!_wcsicmp(argv[1], L"--unload"))
        rc = DoUnload(dev);
    else if (argc >= 4 && !_wcsicmp(argv[1], L"--unmap"))
        rc = DoUnmap(dev, argv[2], argv[3]);
    else if (argc >= 3)
        rc = DoMap(dev, argv[1], argv[2]);
    else
    {
        wprintf(L"usage: %s <dll> <exe|pid>\n", argv[0]);
        rc = 1;
    }

    CloseHandle(dev);
    return rc;
}
'@
if ($Apply) { Save-Norm $ldr $t } else { Write-Host "dry: $ldr ok" }

Write-Host ""
if ($Apply) {
    Write-Host "all patches applied. build with /Gs- and both projects." -ForegroundColor Green
} else {
    Write-Host "dry run clean - rerun with -Apply to write." -ForegroundColor Yellow
}