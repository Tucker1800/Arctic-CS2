#include <ntddk.h>
#include <ntimage.h>
#include "ArcticMapper.h"

/* ntddk.h declares KeStackAttachProcess against PRKAPC_STATE but never defines
   either name. Supply them before the first use. Layout is byte-identical to
   wdm.h; the anonymous bitfield unions are flattened to plain bytes so this
   compiles in C mode. */
typedef struct _KAPC_STATE
{
    LIST_ENTRY ApcListHead[2];
    struct _KPROCESS* Process;
    UCHAR InProgressFlags;
    BOOLEAN KernelApcPending;
    UCHAR UserApcPendingAll;
} KAPC_STATE, * PKAPC_STATE, * PRKAPC_STATE;

NTKERNELAPI
VOID
KeStackAttachProcess(
    _Inout_ PEPROCESS Process,
    _Out_ PRKAPC_STATE ApcState
);

NTKERNELAPI
VOID
KeUnstackDetachProcess(
    _In_ PRKAPC_STATE ApcState
);

NTSYSAPI NTSTATUS NTAPI RtlCreateUserThread(HANDLE ProcessHandle,
    PSECURITY_DESCRIPTOR SecurityDescriptor, BOOLEAN CreateSuspended, ULONG StackZeroBits,
    SIZE_T MaximumStackSize, SIZE_T InitialStackSize, PVOID StartAddress, PVOID StartParameter,
    PHANDLE ThreadHandle, PCLIENT_ID ClientId);

static PDEVICE_OBJECT gDevice;
static ULONG_PTR gDriverPtr;

// ---------------------------------------------------------------------------
// Every reference in this file is RIP-relative, so the linker emits no .reloc
// section at all, while the header still advertises DYNAMIC_BASE. The kernel
// loader will not accept that combination. This table holds one absolute
// address so at least one relocation has to exist.
static VOID ArcticRelocAnchor(VOID) {}
PVOID g_RelocAnchor[1] = { (PVOID)ArcticRelocAnchor };

// ---------------------------------------------------------------------------
// The mapped image only exists in the target's address space, so every header read
// has to happen attached to it.
static NTSTATUS AttachToProcess(HANDLE process, PEPROCESS* out, KAPC_STATE* apc)
{
    NTSTATUS status = ObReferenceObjectByHandle(process, 0, *PsProcessType, KernelMode, (PVOID*)out, NULL);
    if (!NT_SUCCESS(status)) return status;

    KeStackAttachProcess(*out, apc);
    return STATUS_SUCCESS;
}

static VOID DetachFromProcess(PEPROCESS process, KAPC_STATE* apc)
{
    KeUnstackDetachProcess(apc);
    ObDereferenceObject(process);
}

// ---------------------------------------------------------------------------
// Caller must be attached.
static PVOID FindExport(PVOID image, const char* name)
{
    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)image;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return NULL;

    const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)((const UCHAR*)image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return NULL;

    const IMAGE_DATA_DIRECTORY* dir =
        &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!dir->VirtualAddress || !dir->Size) return NULL;

    const IMAGE_EXPORT_DIRECTORY* exports =
        (const IMAGE_EXPORT_DIRECTORY*)((const UCHAR*)image + dir->VirtualAddress);
    const ULONG* names = (const ULONG*)((const UCHAR*)image + exports->AddressOfNames);
    const USHORT* ordinals = (const USHORT*)((const UCHAR*)image + exports->AddressOfNameOrdinals);
    const ULONG* functions = (const ULONG*)((const UCHAR*)image + exports->AddressOfFunctions);

    for (ULONG i = 0; i < exports->NumberOfNames; ++i)
    {
        const char* candidate = (const char*)image + names[i];
        if (strcmp(candidate, name) == 0)
            return (UCHAR*)image + functions[ordinals[i]];
    }
    return NULL;
}

// ---------------------------------------------------------------------------
// Path is passed separately because the response is written over the same buffered
// IOCTL buffer the request came in on.
static NTSTATUS MapDll(ULONG processId, PCWSTR pathChars, ULONG pathBytes,
    PARCTIC_MAP_RESPONSE response)
{
    NTSTATUS status;
    HANDLE process = NULL, file = NULL, section = NULL;
    PVOID base = NULL;
    SIZE_T viewSize = 0;
    UNICODE_STRING path;
    OBJECT_ATTRIBUTES attributes;
    IO_STATUS_BLOCK ioStatus;
    CLIENT_ID clientId;

    if (!processId || !pathBytes) return STATUS_INVALID_PARAMETER;

    clientId.UniqueProcess = (HANDLE)(ULONG_PTR)processId;
    clientId.UniqueThread = NULL;
    InitializeObjectAttributes(&attributes, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);

    status = ZwOpenProcess(&process, PROCESS_ALL_ACCESS, &attributes, &clientId);
    if (!NT_SUCCESS(status)) return status;

    path.Buffer = (PWSTR)pathChars;
    path.Length = (USHORT)pathBytes;
    path.MaximumLength = (USHORT)(pathBytes + sizeof(WCHAR));
    InitializeObjectAttributes(&attributes, &path, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);

    // FILE_EXECUTE is what makes SEC_IMAGE acceptable. The file stays read-only; the
    // view is made writable by the map call, not by this open.
    status = ZwCreateFile(&file, FILE_READ_DATA | FILE_EXECUTE | SYNCHRONIZE, &attributes,
        &ioStatus, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OPEN,
        FILE_NON_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0);
    if (!NT_SUCCESS(status)) goto done;

    // SEC_IMAGE: the memory manager applies the relocations itself, which is why the
    // image must be built /FIXED:NO and left on disk.
    status = ZwCreateSection(&section, SECTION_ALL_ACCESS, NULL, NULL, PAGE_READONLY, SEC_IMAGE, file);
    if (!NT_SUCCESS(status)) goto done;

    status = ZwMapViewOfSection(section, process, &base, 0, 0, NULL, &viewSize,
        ViewUnmap, 0, PAGE_EXECUTE_READWRITE);
    if (!NT_SUCCESS(status)) goto done;

    response->Base = (ULONG64)base;
    response->MappedSize = (ULONG)viewSize;

done:
    if (section) ZwClose(section);
    if (file) ZwClose(file);
    if (process) ZwClose(process);
    return status;
}

// ---------------------------------------------------------------------------
// Runs an export in the target and waits for it to return. This is how the worker is
// told to stop, and the wait is what makes the unmap safe.
static NTSTATUS CallExport(HANDLE process, PVOID image, const char* name, ULONG timeoutMs)
{
    NTSTATUS status;
    PEPROCESS target = NULL;
    KAPC_STATE apc;
    PVOID function;
    HANDLE thread = NULL;
    LARGE_INTEGER timeout;

    status = AttachToProcess(process, &target, &apc);
    if (!NT_SUCCESS(status)) return status;

    function = FindExport(image, name);
    DetachFromProcess(target, &apc);
    if (!function) return STATUS_PROCEDURE_NOT_FOUND;

    status = RtlCreateUserThread(process, NULL, FALSE, 0, 0, 0, function, image, &thread, NULL);
    if (!NT_SUCCESS(status)) return status;

    timeout.QuadPart = -10000LL * timeoutMs;
    ZwWaitForSingleObject(thread, FALSE, &timeout);
    ZwClose(thread);
    return STATUS_SUCCESS;
}

// ---------------------------------------------------------------------------
static NTSTATUS UnmapDll(PARCTIC_UNMAP_REQUEST request)
{
    NTSTATUS status;
    HANDLE process = NULL;
    OBJECT_ATTRIBUTES attributes;
    CLIENT_ID clientId;

    if (!request->ProcessId || !request->Base) return STATUS_INVALID_PARAMETER;

    clientId.UniqueProcess = (HANDLE)(ULONG_PTR)request->ProcessId;
    clientId.UniqueThread = NULL;
    InitializeObjectAttributes(&attributes, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);

    status = ZwOpenProcess(&process, PROCESS_ALL_ACCESS, &attributes, &clientId);
    if (!NT_SUCCESS(status)) return status;

    // Stop the worker and let it leave the image before the view goes.
    status = CallExport(process, (PVOID)request->Base, "ArcticStop", 5000);
    if (NT_SUCCESS(status))
        CallExport(process, (PVOID)request->Base, "ArcticWaitIdle", 15000);

    status = ZwUnmapViewOfSection(process, (PVOID)request->Base);
    ZwClose(process);
    return status;
}

// ---------------------------------------------------------------------------
static NTSTATUS DispatchCreateClose(PDEVICE_OBJECT device, PIRP irp)
{
    UNREFERENCED_PARAMETER(device);
    irp->IoStatus.Status = STATUS_SUCCESS;
    irp->IoStatus.Information = 0;
    IoCompleteRequest(irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

static NTSTATUS DispatchDeviceControl(PDEVICE_OBJECT device, PIRP irp)
{
    UNREFERENCED_PARAMETER(device);

    PIO_STACK_LOCATION stack = IoGetCurrentIrpStackLocation(irp);
    PVOID input = irp->AssociatedIrp.SystemBuffer;
    const ULONG inputLength = stack->Parameters.DeviceIoControl.InputBufferLength;
    NTSTATUS status = STATUS_INVALID_DEVICE_REQUEST;
    ULONG information = 0;

    switch (stack->Parameters.DeviceIoControl.IoControlCode)
    {
    case IOCTL_ARCTIC_MAP:
        if (input && inputLength >= sizeof(ARCTIC_MAP_REQUEST))
        {
            PARCTIC_MAP_REQUEST request = (PARCTIC_MAP_REQUEST)input;
            ARCTIC_MAP_RESPONSE response = { 0 };

            // Copy the path out before anything writes over the shared buffer.
            ULONG chars = request->PathChars / sizeof(WCHAR);
            if (chars > ARCTIC_MAX_PATH_CHARS) chars = ARCTIC_MAX_PATH_CHARS;

            WCHAR path[ARCTIC_MAX_PATH_CHARS + 1];
            RtlCopyMemory(path, request->Path, chars * sizeof(WCHAR));
            path[chars] = 0;

            response.Status = MapDll(request->ProcessId, path, chars * sizeof(WCHAR), &response);

            RtlCopyMemory(input, &response, sizeof(response));
            status = response.Status;
            information = sizeof(response);
        }
        else
        {
            status = STATUS_BUFFER_TOO_SMALL;
        }
        break;

    case IOCTL_ARCTIC_UNMAP:
        if (input && inputLength >= sizeof(ARCTIC_UNMAP_REQUEST))
        {
            status = UnmapDll((PARCTIC_UNMAP_REQUEST)input);
        }
        else
        {
            status = STATUS_BUFFER_TOO_SMALL;
        }
        break;

    default:
        break;
    }

    irp->IoStatus.Status = status;
    irp->IoStatus.Information = information;
    IoCompleteRequest(irp, IO_NO_INCREMENT);
    return status;
}

static VOID DriverUnload(PDRIVER_OBJECT driver)
{
    UNICODE_STRING name;
    UNREFERENCED_PARAMETER(driver);

    RtlInitUnicodeString(&name, ARCTIC_SYMLINK_NAME);
    IoDeleteSymbolicLink(&name);

    if (gDevice) IoDeleteDevice(gDevice);
}

// ---------------------------------------------------------------------------
// Beacon for a load that dies before anything can log. The service key always
// exists and is writable here, unlike a key we would have to create.
static VOID Report(PCUNICODE_STRING keyPath, ULONG step, NTSTATUS status)
{
    HANDLE key = NULL;
    OBJECT_ATTRIBUTES attributes;
    UNICODE_STRING valueName;
    ULONG_PTR pointer = gDriverPtr;

    if (!keyPath) return;

    InitializeObjectAttributes(&attributes, (PUNICODE_STRING)keyPath,
        OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    if (!NT_SUCCESS(ZwOpenKey(&key, KEY_SET_VALUE, &attributes))) return;

    RtlInitUnicodeString(&valueName, L"Step");
    ZwSetValueKey(key, &valueName, 0, REG_DWORD, &step, sizeof(step));
    RtlInitUnicodeString(&valueName, L"Status");
    ZwSetValueKey(key, &valueName, 0, REG_DWORD, &status, sizeof(status));
    RtlInitUnicodeString(&valueName, L"DriverPtr");
    ZwSetValueKey(key, &valueName, 0, REG_QWORD, &pointer, sizeof(pointer));

    ZwClose(key);
}

NTSTATUS DriverEntry(PDRIVER_OBJECT driver, PUNICODE_STRING registryPath)
{
    UNICODE_STRING deviceName, symlinkName;
    NTSTATUS status;

    // Keeps the relocation anchor referenced and therefore in the image.
    g_RelocAnchor[0] = (PVOID)ArcticRelocAnchor;

    gDriverPtr = (ULONG_PTR)driver;
    Report(registryPath, 1, 0);
    DbgPrint("ArcticMapper: DriverEntry driver=%p\n", driver);

    RtlInitUnicodeString(&deviceName, ARCTIC_DEVICE_NAME);
    RtlInitUnicodeString(&symlinkName, ARCTIC_SYMLINK_NAME);

    Report(registryPath, 2, 0);
    status = IoCreateDevice(driver, 0, &deviceName, FILE_DEVICE_UNKNOWN, 0, FALSE, &gDevice);
    Report(registryPath, 3, status);
    if (!NT_SUCCESS(status)) return status;

    gDevice->Flags |= DO_BUFFERED_IO;
    gDevice->Flags &= ~DO_DEVICE_INITIALIZING;

    Report(registryPath, 4, 0);
    status = IoCreateSymbolicLink(&symlinkName, &deviceName);
    Report(registryPath, 5, status);
    if (!NT_SUCCESS(status))
    {
        IoDeleteDevice(gDevice);
        gDevice = NULL;
        return status;
    }

    driver->MajorFunction[IRP_MJ_CREATE] = DispatchCreateClose;
    driver->MajorFunction[IRP_MJ_CLOSE] = DispatchCreateClose;
    driver->MajorFunction[IRP_MJ_DEVICE_CONTROL] = DispatchDeviceControl;
    driver->DriverUnload = DriverUnload;

    Report(registryPath, 6, STATUS_SUCCESS);
    DbgPrint("ArcticMapper: DriverEntry ok\n");
    return STATUS_SUCCESS;
}