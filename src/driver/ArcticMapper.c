#include <ntddk.h>
#include <ntimage.h>
#include "ArcticMapper.h"

/* ntddk.h declares KeStackAttachProcess against PRKAPC_STATE but never defines
   either name. Supply them before the first use. Layout is byte-identical to
   wdm.h; the anonymous bitfield unions are flattened to plain bytes so this
   compiles in C mode. The guard keeps this working if the translation unit is
   ever switched to wdm.h or ntifs.h, which define all of it themselves. */
#if !defined(_WDM_) && !defined(_NTIFS_)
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

NTSYSAPI PVOID NTAPI PsGetThreadTeb(PKTHREAD Thread);
#endif

// Process access rights live in winnt.h, which ntddk.h does not include. Values are
// the documented user-mode ones; guard so a future include that does define them wins.
#ifndef PROCESS_CREATE_THREAD
#define PROCESS_CREATE_THREAD       0x0002
#endif
#ifndef PROCESS_VM_OPERATION
#define PROCESS_VM_OPERATION        0x0008
#endif
#ifndef PROCESS_VM_READ
#define PROCESS_VM_READ             0x0010
#endif
#ifndef PROCESS_VM_WRITE
#define PROCESS_VM_WRITE            0x0020
#endif
#ifndef PROCESS_QUERY_INFORMATION
#define PROCESS_QUERY_INFORMATION   0x0400
#endif
#ifndef SYNCHRONIZE
#define SYNCHRONIZE                 0x00100000L
#endif

// Rights actually needed: read the export table, write the IAT, map the section,
// create the handshake thread, wait on it, shadow the TEB.
#define ARCTIC_PROCESS_RIGHTS \
    (PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ | \
     PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | SYNCHRONIZE)

#define ARCTIC_TAG 'cvAM'

// TEB is 0x1000-aligned and occupies two pages (TEB plus the TLS bitmap). Both are
// shadowed together so a loader that touches the bitmap does not walk off.
#define ARCTIC_TEB_SIZE 0x2000
#define ARCTIC_TEB_PEB  0x60        // TEB->ProcessEnvironmentBlock on x64

typedef PVOID(NTAPI* PFN_PS_GET_PEB)(PEPROCESS);
typedef PVOID(NTAPI* PFN_PS_GET_WOW64)(PEPROCESS);
typedef NTSTATUS(NTAPI* PFN_LDR_LOAD_DLL)(PWSTR searchPath, PULONG flags,
    PUNICODE_STRING name, PVOID* base);

typedef struct _ARCTIC_VIEW
{
    LIST_ENTRY Link;
    ULONG      ProcessId;
    ULONG64    Base;
} ARCTIC_VIEW;

static PDEVICE_OBJECT gDevice;
static ULONG_PTR gDriverPtr;
static LIST_ENTRY gViews;
static FAST_MUTEX gViewLock;

static PFN_PS_GET_PEB g_pfnGetPeb;
static PFN_PS_GET_WOW64 g_pfnWow64;
<<<<<<< HEAD
static PFN_LDR_LOAD_DLL g_pfnLdrLoadDll;
static UNICODE_STRING gServiceKey;
=======
>>>>>>> e90d02495308ae5c26ec9f1a5a74a51a149d69d8

// ---------------------------------------------------------------------------
// Every reference in this file is RIP-relative, so the linker emits no .reloc
// section at all, while the header still advertises DYNAMIC_BASE. The kernel
// loader will not accept that combination. This table holds one absolute
// address so at least one relocation has to exist.
static VOID ArcticRelocAnchor(VOID) {}
PVOID g_RelocAnchor[1] = { (PVOID)ArcticRelocAnchor };

// ---------------------------------------------------------------------------
static PVOID GetPeb(PEPROCESS process)
{
    if (!g_pfnGetPeb)
    {
        UNICODE_STRING name;
        RtlInitUnicodeString(&name, L"PsGetProcessPeb");
        g_pfnGetPeb = (PFN_PS_GET_PEB)MmGetSystemRoutineAddress(&name);
    }
    return g_pfnGetPeb ? g_pfnGetPeb(process) : NULL;
}

static BOOLEAN IsWow64(PEPROCESS process)
{
    if (!g_pfnWow64)
    {
        UNICODE_STRING name;
        RtlInitUnicodeString(&name, L"PsGetProcessWow64Process");
        g_pfnWow64 = (PFN_PS_GET_WOW64)MmGetSystemRoutineAddress(&name);
    }
    return g_pfnWow64 && g_pfnWow64(process) != NULL;
}

// ---------------------------------------------------------------------------
static VOID TrackView(ULONG processId, ULONG64 base)
{
    ARCTIC_VIEW* view = ExAllocatePoolWithTag(NonPagedPool, sizeof(*view), ARCTIC_TAG);
    if (!view) return;

    view->ProcessId = processId;
    view->Base = base;

    ExAcquireFastMutex(&gViewLock);
    InsertTailList(&gViews, &view->Link);
    ExReleaseFastMutex(&gViewLock);
}

static VOID UntrackView(ULONG processId, ULONG64 base)
{
    ExAcquireFastMutex(&gViewLock);
    for (LIST_ENTRY* it = gViews.Flink; it != &gViews; it = it->Flink)
    {
        ARCTIC_VIEW* view = CONTAINING_RECORD(it, ARCTIC_VIEW, Link);
        if (view->ProcessId == processId && view->Base == base)
        {
            RemoveEntryList(it);
            ExReleaseFastMutex(&gViewLock);
            ExFreePoolWithTag(view, ARCTIC_TAG);
            return;
        }
    }
    ExReleaseFastMutex(&gViewLock);
}

// ---------------------------------------------------------------------------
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
// The current thread's TEB lives in the calling process and is not mapped once we
// are attached to the target, so every TEB read - ours and ntdll's - faults. Map a
// copy of it into the target at the same address: that address is free there, so the
// unchanged pointer becomes valid again and points at a TEB whose PEB field is the
// target's.
typedef struct _ARCTIC_TEB_SHADOW
{
    PVOID   Address;
    BOOLEAN Active;
} ARCTIC_TEB_SHADOW;

static NTSTATUS ShadowTeb(HANDLE process, PVOID peb, ARCTIC_TEB_SHADOW* shadow)
{
    PVOID teb = PsGetThreadTeb(KeGetCurrentThread());
    NTSTATUS status;
    PVOID at;
    SIZE_T size = ARCTIC_TEB_SIZE;

    shadow->Address = NULL;
    shadow->Active = FALSE;
    if (!teb) return STATUS_NOT_FOUND;

    at = teb;
    status = ZwAllocateVirtualMemory(process, &at, 0, &size,
        MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!NT_SUCCESS(status)) return status;

    if (at != teb)
    {
        size = 0;
        ZwFreeVirtualMemory(process, &at, &size, MEM_RELEASE);
        return STATUS_CONFLICTING_ADDRESSES;
    }

    // Now that the address resolves in the target, copy the real TEB into it and
    // repoint the PEB. Reading the original here would read our own copy, so the
    // contents are captured before the call by the caller.
    *(PVOID*)((PUCHAR)teb + ARCTIC_TEB_PEB) = peb;
    shadow->Address = teb;
    shadow->Active = TRUE;
    return STATUS_SUCCESS;
}

static VOID UnshadowTeb(HANDLE process, ARCTIC_TEB_SHADOW* shadow)
{
    PVOID at;
    SIZE_T size = 0;

    if (!shadow->Active) return;
    at = shadow->Address;
    ZwFreeVirtualMemory(process, &at, &size, MEM_RELEASE);
    shadow->Active = FALSE;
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

// Caller must be attached.
static PVOID FindModuleByBaseDllName(PVOID peb, const char* name)
{
    if (!peb) return NULL;

    PVOID ldr = *(PVOID*)((PUCHAR)peb + 0x18);
    if (!ldr) return NULL;

    LIST_ENTRY* head = (LIST_ENTRY*)((PUCHAR)ldr + 0x10);
    for (LIST_ENTRY* it = head->Flink; it != head && it != NULL; it = it->Flink)
    {
        const UNICODE_STRING* baseName = (const UNICODE_STRING*)((PUCHAR)it + 0x58);
        const PVOID dllBase = *(PVOID*)((PUCHAR)it + 0x30);
        const char* candidate = name;
        const WCHAR* wide = baseName->Buffer;

        if (!wide || !dllBase) continue;

        while (*candidate && *wide && (WCHAR)*candidate == *wide)
        {
            ++candidate;
            ++wide;
        }
        if (!*candidate && !*wide) return dllBase;
    }
    return NULL;
}

// ---------------------------------------------------------------------------
static VOID WidenAscii(const char* src, WCHAR* dst, ULONG cchMax)
{
    ULONG i = 0;
    for (; src[i] && i + 1 < cchMax; ++i) dst[i] = (WCHAR)(UCHAR)src[i];
    dst[i] = 0;
}

// Fallback for anything the loader did not hand us a base for. Caller must be
// attached. Resolved per call: ntdll's base differs between processes and a cached
// pointer from a previous target is only valid by luck.
static PVOID LoadInTarget(HANDLE process, PVOID peb, const char* name)
{
    WCHAR wide[128];
    UNICODE_STRING us;
    PVOID base = NULL;
    PVOID ntdll;
    PFN_LDR_LOAD_DLL load;
    ARCTIC_TEB_SHADOW shadow;
    UCHAR savedTeb[ARCTIC_TEB_SIZE];
    ULONG flags = 0;

    if (!peb) return NULL;

    ntdll = FindModuleByBaseDllName(peb, "ntdll.dll");
    if (!ntdll) return NULL;
    load = (PFN_LDR_LOAD_DLL)FindExport(ntdll, "LdrLoadDll");
    if (!load) return NULL;

    WidenAscii(name, wide, RTL_NUMBER_OF(wide));
    RtlInitUnicodeString(&us, wide);

    // Capture the real TEB before the shadow is mapped over its address.
    {
        PVOID teb = PsGetThreadTeb(KeGetCurrentThread());
        if (teb) RtlCopyMemory(savedTeb, teb, ARCTIC_TEB_SIZE);
    }

    if (!NT_SUCCESS(ShadowTeb(process, peb, &shadow))) return NULL;
    RtlCopyMemory(shadow.Address, savedTeb, ARCTIC_TEB_SIZE);
    *(PVOID*)((PUCHAR)shadow.Address + ARCTIC_TEB_PEB) = peb;

    if (!NT_SUCCESS(load(NULL, &flags, &us, &base))) base = NULL;

    UnshadowTeb(process, &shadow);

    // An apiset load succeeds without the name ever entering the module list, so the
    // returned base is the only usable answer; the PEB lookup is the fallback for
    // the real-DLL case.
    return base ? base : FindModuleByBaseDllName(peb, name);
}

// ---------------------------------------------------------------------------
// One level of export lookup with forwarding followed. Every offset is bounded by
// the image so a malformed table walks off into nothing rather than into an
// unhandled fault.
static NTSTATUS ResolveInModule(HANDLE process, PVOID peb, PVOID module, ULONG imageSize,
    const char* name, ULONG ordinal, BOOLEAN byOrdinal, ULONG depth, PVOID* out)
{
    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)module;
    const IMAGE_NT_HEADERS64* nt;
    const IMAGE_DATA_DIRECTORY* dir;
    const IMAGE_EXPORT_DIRECTORY* exports;
    ULONG rva = 0;

    *out = NULL;
    if (depth > 8) return STATUS_TOO_MANY_LINKS;
    if (!imageSize) return STATUS_INVALID_IMAGE_FORMAT;

    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return STATUS_INVALID_IMAGE_FORMAT;
    nt = (const IMAGE_NT_HEADERS64*)((const UCHAR*)module + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return STATUS_INVALID_IMAGE_FORMAT;

    dir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!dir->VirtualAddress || !dir->Size) return STATUS_PROCEDURE_NOT_FOUND;
    if (dir->VirtualAddress + dir->Size > imageSize) return STATUS_INVALID_IMAGE_FORMAT;

    exports = (const IMAGE_EXPORT_DIRECTORY*)((const UCHAR*)module + dir->VirtualAddress);
    if (exports->AddressOfNames >= imageSize ||
        exports->AddressOfNameOrdinals >= imageSize ||
        exports->AddressOfFunctions >= imageSize)
        return STATUS_INVALID_IMAGE_FORMAT;

<<<<<<< HEAD
    // Never trust BaseCount further than the image's own descriptor count: a layout
    // disagreement between loader and driver then costs a fallback lookup instead of
    // a wild pointer.
    ULONG realCount = 0;
    for (IMAGE_IMPORT_DESCRIPTOR* d = descriptor; d->Name; ++d) ++realCount;
    if (baseCount > realCount) baseCount = realCount;

=======
    if (byOrdinal)
    {
        if (ordinal < exports->Base) return STATUS_PROCEDURE_NOT_FOUND;
        if (ordinal - exports->Base >= exports->NumberOfFunctions) return STATUS_PROCEDURE_NOT_FOUND;
        rva = ((const ULONG*)((const UCHAR*)module + exports->AddressOfFunctions))[ordinal - exports->Base];
    }
    else
    {
        const ULONG* names = (const ULONG*)((const UCHAR*)module + exports->AddressOfNames);
        const USHORT* ords = (const USHORT*)((const UCHAR*)module + exports->AddressOfNameOrdinals);
        const ULONG* funcs = (const ULONG*)((const UCHAR*)module + exports->AddressOfFunctions);
        BOOLEAN found = FALSE;

        for (ULONG i = 0; i < exports->NumberOfNames; ++i)
        {
            if (names[i] >= imageSize) continue;
            if (strcmp((const char*)module + names[i], name) != 0) continue;
            if (ords[i] >= exports->NumberOfFunctions) return STATUS_PROCEDURE_NOT_FOUND;
            rva = funcs[ords[i]];
            found = TRUE;
            break;
        }
        if (!found) return STATUS_PROCEDURE_NOT_FOUND;
    }
    if (!rva || rva >= imageSize) return STATUS_PROCEDURE_NOT_FOUND;

    // A forwarder is an RVA that lands inside the export directory. Almost all of
    // kernel32 is one of these on current Windows, so this is the common case, not
    // an edge: without it the IAT receives a pointer to the forwarder string.
    if (rva >= dir->VirtualAddress && rva < dir->VirtualAddress + dir->Size)
    {
        const char* forward = (const char*)module + rva;
        const char* dot = forward;
        CHAR dllName[128];
        ULONG n = 0;
        PVOID next;
        BOOLEAN fwdOrdinal;
        ULONG fwdValue = 0;

        while (*dot && *dot != '.') ++dot;
        if (*dot != '.' || dot == forward) return STATUS_INVALID_IMAGE_FORMAT;

        for (; forward + n < dot; ++n)
        {
            if (n + 5 >= RTL_NUMBER_OF(dllName)) return STATUS_BUFFER_TOO_SMALL;
            dllName[n] = forward[n];
        }

        // Forwarders normally carry the extension already; add it when they do not.
        if (n < 4 || _stricmp(dllName + n - 4, ".dll") != 0)
        {
            dllName[n++] = '.';
            dllName[n++] = 'd';
            dllName[n++] = 'l';
            dllName[n++] = 'l';
        }
        dllName[n] = 0;

        if (dot[1] == '#')
        {
            const char* digits = dot + 2;
            fwdOrdinal = TRUE;
            while (*digits >= '0' && *digits <= '9')
                fwdValue = fwdValue * 10 + (ULONG)(*digits++ - '0');
        }
        else
        {
            fwdOrdinal = FALSE;
        }

        next = FindModuleByBaseDllName(peb, dllName);
        if (!next) next = LoadInTarget(process, peb, dllName);
        if (!next) return STATUS_DLL_NOT_FOUND;

        {
            const IMAGE_DOS_HEADER* nd = (const IMAGE_DOS_HEADER*)next;
            const IMAGE_NT_HEADERS64* nn;
            ULONG nextSize = 0;
            if (nd->e_magic == IMAGE_DOS_SIGNATURE)
            {
                nn = (const IMAGE_NT_HEADERS64*)((const UCHAR*)next + nd->e_lfanew);
                if (nn->Signature == IMAGE_NT_SIGNATURE) nextSize = nn->OptionalHeader.SizeOfImage;
            }
            if (!nextSize) return STATUS_INVALID_IMAGE_FORMAT;
            return ResolveInModule(process, peb, next, nextSize,
                fwdOrdinal ? NULL : dot + 1, fwdValue, fwdOrdinal, depth + 1, out);
        }
    }

    *out = (UCHAR*)module + rva;
    return STATUS_SUCCESS;
}

// Caller must be attached and the view must be writable.
static NTSTATUS ResolveImports(HANDLE process, PVOID image, ULONG imageSize, PVOID peb,
    const ULONG64* bases, ULONG baseCount)
{
    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)image;
    const IMAGE_NT_HEADERS64* nt;
    const IMAGE_DATA_DIRECTORY* dir;
    IMAGE_IMPORT_DESCRIPTOR* descriptor;
>>>>>>> e90d02495308ae5c26ec9f1a5a74a51a149d69d8
    ULONG index = 0;

    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return STATUS_INVALID_IMAGE_FORMAT;

    nt = (const IMAGE_NT_HEADERS64*)((const UCHAR*)image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return STATUS_INVALID_IMAGE_FORMAT;

    dir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir->VirtualAddress) return STATUS_SUCCESS;
    if (dir->VirtualAddress + dir->Size > imageSize) return STATUS_INVALID_IMAGE_FORMAT;

    descriptor = (IMAGE_IMPORT_DESCRIPTOR*)((UCHAR*)image + dir->VirtualAddress);

    for (; descriptor->Name; ++descriptor, ++index)
    {
        const char* moduleName;
        PVOID module;
        const ULONG64* names;
        ULONG64* thunks;

        if (descriptor->Name >= imageSize) return STATUS_INVALID_IMAGE_FORMAT;
        moduleName = (const char*)image + descriptor->Name;

        module = (index < baseCount && bases[index]) ? (PVOID)(ULONG_PTR)bases[index] : NULL;
        if (!module) module = FindModuleByBaseDllName(peb, moduleName);
        if (!module) module = LoadInTarget(process, peb, moduleName);
        if (!module) return STATUS_PROCEDURE_NOT_FOUND;

        // OriginalFirstThunk may be absent in bound/hand-built images; fall back to
        // FirstThunk, which still holds the names until we overwrite it.
        {
            const ULONG nameRva = descriptor->OriginalFirstThunk
                ? descriptor->OriginalFirstThunk : descriptor->FirstThunk;
            if (nameRva >= imageSize || descriptor->FirstThunk >= imageSize)
                return STATUS_INVALID_IMAGE_FORMAT;
            names = (const ULONG64*)((UCHAR*)image + nameRva);
        }
        // 64-bit thunks. Writing these as ULONG truncated every pointer to its low
        // half, which is a low-memory address the target has nothing mapped at.
        thunks = (ULONG64*)((UCHAR*)image + descriptor->FirstThunk);

        for (; *names; ++names, ++thunks)
        {
            PVOID function = NULL;
            NTSTATUS status;
            ULONG moduleSize;

            if ((ULONG_PTR)thunks + sizeof(*thunks) > (ULONG_PTR)image + imageSize)
                return STATUS_INVALID_IMAGE_FORMAT;

            {
                const IMAGE_DOS_HEADER* md = (const IMAGE_DOS_HEADER*)module;
                const IMAGE_NT_HEADERS64* mn;
                if (md->e_magic != IMAGE_DOS_SIGNATURE) return STATUS_INVALID_IMAGE_FORMAT;
                mn = (const IMAGE_NT_HEADERS64*)((const UCHAR*)module + md->e_lfanew);
                if (mn->Signature != IMAGE_NT_SIGNATURE) return STATUS_INVALID_IMAGE_FORMAT;
                moduleSize = mn->OptionalHeader.SizeOfImage;
            }

            if (*names & IMAGE_ORDINAL_FLAG64)
                status = ResolveInModule(process, peb, module, moduleSize, NULL,
                    (ULONG)(*names & 0xFFFF), TRUE, 0, &function);
            else
            {
                const ULONG nameOffset = (ULONG)*names;
                if (nameOffset >= imageSize) return STATUS_INVALID_IMAGE_FORMAT;
                status = ResolveInModule(process, peb, module, moduleSize,
                    (const char*)image + nameOffset + sizeof(WORD), 0, FALSE, 0, &function);
            }

            if (!NT_SUCCESS(status)) return status;
            *thunks = (ULONG64)(ULONG_PTR)function;
        }
    }
    return STATUS_SUCCESS;
}

// ---------------------------------------------------------------------------
static NTSTATUS CallExport(HANDLE process, PVOID image, const char* name, ULONG timeoutMs);
static VOID Report(PCUNICODE_STRING keyPath, ULONG step, NTSTATUS status);

static NTSTATUS MapDll(ULONG processId, PCWSTR pathChars, ULONG pathBytes,
    const ULONG64* bases, ULONG baseCount, PARCTIC_MAP_RESPONSE response)
{
    NTSTATUS status;
    HANDLE process = NULL, file = NULL, section = NULL;
    PEPROCESS target = NULL;
    KAPC_STATE apc;
    PVOID base = NULL;
    SIZE_T viewSize = 0;
    UNICODE_STRING path;
    OBJECT_ATTRIBUTES attributes;
    IO_STATUS_BLOCK ioStatus;
    CLIENT_ID clientId;
    ULONG imageSize = 0;

    if (!processId || !pathBytes) return STATUS_INVALID_PARAMETER;

    clientId.UniqueProcess = (HANDLE)(ULONG_PTR)processId;
    clientId.UniqueThread = NULL;
    InitializeObjectAttributes(&attributes, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);

    status = ZwOpenProcess(&process, ARCTIC_PROCESS_RIGHTS, &attributes, &clientId);
    if (!NT_SUCCESS(status)) return status;
    Report(&gServiceKey, 10, status);

    // A 32-bit target needs a 32-bit image and vice versa.
    status = ObReferenceObjectByHandle(process, 0, *PsProcessType, KernelMode, (PVOID*)&target, NULL);
    if (!NT_SUCCESS(status)) goto done;

    if (IsWow64(target))
    {
        status = STATUS_IMAGE_MACHINE_TYPE_MISMATCH;
        goto done;
    }
    ObDereferenceObject(target);
    target = NULL;
    Report(&gServiceKey, 11, 0);

    path.Buffer = (PWSTR)pathChars;
    path.Length = (USHORT)pathBytes;
    path.MaximumLength = (USHORT)(pathBytes + sizeof(WCHAR));
    InitializeObjectAttributes(&attributes, &path, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);

    // FILE_EXECUTE is what makes SEC_IMAGE acceptable. The file stays read-only; the
    // view is made writable by the map call, not by this open.
    status = ZwCreateFile(&file, FILE_READ_DATA | FILE_EXECUTE | SYNCHRONIZE, &attributes,
        &ioStatus, NULL, FILE_ATTRIBUTE_NORMAL,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, FILE_OPEN,
        FILE_NON_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0);
    if (!NT_SUCCESS(status)) goto done;
    Report(&gServiceKey, 12, status);

    // SEC_IMAGE: the memory manager applies the relocations itself, which is why the
    // image must be built /FIXED:NO and left on disk.
    status = ZwCreateSection(&section, SECTION_ALL_ACCESS, NULL, NULL, PAGE_READONLY, SEC_IMAGE, file);
    if (!NT_SUCCESS(status)) goto done;
    Report(&gServiceKey, 13, status);

    status = ZwMapViewOfSection(section, process, &base, 0, 0, NULL, &viewSize,
        ViewUnmap, 0, PAGE_EXECUTE_READWRITE);
    if (!NT_SUCCESS(status)) goto done;
    Report(&gServiceKey, 14, status);

    status = AttachToProcess(process, &target, &apc);
    if (!NT_SUCCESS(status))
    {
        ZwUnmapViewOfSection(process, base);
        goto done;
    }
    Report(&gServiceKey, 15, 0);

<<<<<<< HEAD
    status = ResolveImports(base, GetPeb(target), bases, baseCount);
    Report(&gServiceKey, 16, status);
=======
    // Everything below touches target memory through raw pointers. None of it has a
    // handler above it, so a single bad read here is a 0x3B bugcheck rather than a
    // failed IOCTL.
    __try
    {
        const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)base;
        if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        {
            status = STATUS_INVALID_IMAGE_FORMAT;
        }
        else
        {
            const IMAGE_NT_HEADERS64* nt =
                (const IMAGE_NT_HEADERS64*)((const UCHAR*)base + dos->e_lfanew);
            if (nt->Signature != IMAGE_NT_SIGNATURE)
            {
                status = STATUS_INVALID_IMAGE_FORMAT;
            }
            else
            {
                imageSize = nt->OptionalHeader.SizeOfImage;
                status = ResolveImports(process, base, imageSize, GetPeb(target), bases, baseCount);
            }
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        status = GetExceptionCode();
        if (NT_SUCCESS(status)) status = STATUS_UNSUCCESSFUL;
    }

>>>>>>> e90d02495308ae5c26ec9f1a5a74a51a149d69d8
    DetachFromProcess(target, &apc);
    target = NULL;

    if (!NT_SUCCESS(status))
    {
        ZwUnmapViewOfSection(process, base);
        goto done;
    }

    // Nothing ran the entry point, so DllMain never ran. ArcticInit is the
    // replacement and does everything DllMain would have. Only an absent export is
    // tolerated, for an image that needs no init at all.
    status = CallExport(process, base, "ArcticInit", 20000);
    Report(&gServiceKey, 17, status);
    if (status == STATUS_PROCEDURE_NOT_FOUND)
        status = STATUS_SUCCESS;

    if (!NT_SUCCESS(status))
    {
        ZwUnmapViewOfSection(process, base);
        goto done;
    }

    Report(&gServiceKey, 18, 0);
    response->Base = (ULONG64)base;
    response->MappedSize = (ULONG)viewSize;

done:
    if (target) ObDereferenceObject(target);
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
    status = ZwWaitForSingleObject(thread, TRUE, &timeout);

    // A thread that ran to completion still reports success from the wait, so the
    // exit status is what distinguishes a clean return from a faulted or failed one.
    if (NT_SUCCESS(status))
    {
        THREAD_BASIC_INFORMATION info;
        ULONG got = 0;
        NTSTATUS queried = ZwQueryInformationThread(thread, ThreadBasicInformation,
            &info, sizeof(info), &got);
        if (NT_SUCCESS(queried)) status = info.ExitStatus;
    }

    ZwClose(thread);

    // A timeout means the worker is still inside the image, so the caller must not
    // unmap yet.
    return status;
}

// ---------------------------------------------------------------------------
static NTSTATUS UnmapDll(ULONG processId, ULONG64 base)
{
    NTSTATUS status;
    HANDLE process = NULL;
    OBJECT_ATTRIBUTES attributes;
    CLIENT_ID clientId;

    if (!processId || !base) return STATUS_INVALID_PARAMETER;

    clientId.UniqueProcess = (HANDLE)(ULONG_PTR)processId;
    clientId.UniqueThread = NULL;
    InitializeObjectAttributes(&attributes, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);

    status = ZwOpenProcess(&process, ARCTIC_PROCESS_RIGHTS, &attributes, &clientId);
    if (!NT_SUCCESS(status)) return status;

    // Stop the worker and let it leave the image before the view goes. A missing
    // ArcticInit/ArcticStop is tolerated: the image may need no init at all.
    status = CallExport(process, (PVOID)base, "ArcticStop", 5000);
    if (status == STATUS_PROCEDURE_NOT_FOUND)
        status = STATUS_SUCCESS;

    if (NT_SUCCESS(status))
    {
        status = CallExport(process, (PVOID)base, "ArcticWaitIdle", 15000);
        if (status == STATUS_PROCEDURE_NOT_FOUND)
            status = STATUS_SUCCESS;
    }

    if (!NT_SUCCESS(status))
    {
        ZwClose(process);
        return status;
    }

    status = ZwUnmapViewOfSection(process, (PVOID)base);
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
    const ULONG outputLength = stack->Parameters.DeviceIoControl.OutputBufferLength;
    NTSTATUS status = STATUS_INVALID_DEVICE_REQUEST;
    ULONG information = 0;

    switch (stack->Parameters.DeviceIoControl.IoControlCode)
    {
    case IOCTL_ARCTIC_MAP:
    {
        if (!input || inputLength < sizeof(ARCTIC_MAP_REQUEST))
        {
            status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        if (outputLength < sizeof(ARCTIC_MAP_RESPONSE))
        {
            status = STATUS_BUFFER_TOO_SMALL;
            break;
        }

        PARCTIC_MAP_REQUEST request = (PARCTIC_MAP_REQUEST)input;
        ARCTIC_MAP_RESPONSE response = { 0 };

        ULONG baseCount = request->BaseCount;
        if (baseCount > ARCTIC_MAX_BASES) baseCount = ARCTIC_MAX_BASES;

        const ULONG header = sizeof(ARCTIC_MAP_REQUEST);
        const ULONG basesBytes = baseCount * sizeof(ULONG64);
        if (inputLength < header + basesBytes)
        {
            status = STATUS_BUFFER_TOO_SMALL;
            break;
        }

        // Copy the path out before anything writes over the shared buffer, and never
        // read past the bytes the caller actually supplied.
        const ULONG available = (inputLength - header - basesBytes) / sizeof(WCHAR);
        ULONG chars = request->PathChars / sizeof(WCHAR);

        if (chars > ARCTIC_MAX_PATH_CHARS) chars = ARCTIC_MAX_PATH_CHARS;
        if (chars > available) chars = available;
        if (!chars)
        {
            status = STATUS_BUFFER_TOO_SMALL;
            break;
        }

        const WCHAR* pathSrc = (const WCHAR*)((const UCHAR*)input + header + basesBytes);
        WCHAR path[ARCTIC_MAX_PATH_CHARS + 1];
        RtlCopyMemory(path, pathSrc, chars * sizeof(WCHAR));
        path[chars] = 0;

        Report(&gServiceKey, 9, (NTSTATUS)baseCount);

        response.Status = MapDll(request->ProcessId, path, chars * sizeof(WCHAR),
            (const ULONG64*)((const UCHAR*)input + header), baseCount, &response);

        if (NT_SUCCESS(response.Status))
            TrackView(request->ProcessId, response.Base);

        RtlCopyMemory(input, &response, sizeof(response));
        status = response.Status;
        information = sizeof(response);
        break;
    }

    case IOCTL_ARCTIC_UNMAP:
    {
        if (!input || inputLength < sizeof(ARCTIC_UNMAP_REQUEST))
        {
            status = STATUS_BUFFER_TOO_SMALL;
            break;
        }

        PARCTIC_UNMAP_REQUEST request = (PARCTIC_UNMAP_REQUEST)input;
        status = UnmapDll(request->ProcessId, request->Base);
        if (NT_SUCCESS(status))
            UntrackView(request->ProcessId, request->Base);
        break;
    }

    default:
        break;
    }

    irp->IoStatus.Status = status;
    irp->IoStatus.Information = information;
    IoCompleteRequest(irp, IO_NO_INCREMENT);
    return status;
}

// ---------------------------------------------------------------------------
static VOID DriverUnload(PDRIVER_OBJECT driver)
{
    UNICODE_STRING name;
    UNREFERENCED_PARAMETER(driver);

    while (!IsListEmpty(&gViews))
    {
        LIST_ENTRY* entry = RemoveHeadList(&gViews);
        ARCTIC_VIEW* view = CONTAINING_RECORD(entry, ARCTIC_VIEW, Link);
        UnmapDll(view->ProcessId, view->Base);
        ExFreePoolWithTag(view, ARCTIC_TAG);
    }

    RtlInitUnicodeString(&name, ARCTIC_SYMLINK_NAME);
    IoDeleteSymbolicLink(&name);

    if (gDevice) IoDeleteDevice(gDevice);

    // Last, in case anything above beacons.
    if (gServiceKey.Buffer)
    {
        ExFreePoolWithTag(gServiceKey.Buffer, ARCTIC_TAG);
        gServiceKey.Buffer = NULL;
        gServiceKey.Length = 0;
        gServiceKey.MaximumLength = 0;
    }
}

// ---------------------------------------------------------------------------
static VOID Report(PCUNICODE_STRING keyPath, ULONG step, NTSTATUS status)
{
    HANDLE key = NULL;
    OBJECT_ATTRIBUTES attributes;
    UNICODE_STRING valueName;
    ULONG_PTR pointer = gDriverPtr;

    if (!keyPath || !keyPath->Buffer) return;

    InitializeObjectAttributes(&attributes, (PUNICODE_STRING)keyPath,
        OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    if (!NT_SUCCESS(ZwOpenKey(&key, KEY_SET_VALUE, &attributes))) return;

    RtlInitUnicodeString(&valueName, L"Step");
    ZwSetValueKey(key, &valueName, 0, REG_DWORD, &step, sizeof(step));
    RtlInitUnicodeString(&valueName, L"Status");
    ZwSetValueKey(key, &valueName, 0, REG_DWORD, &status, sizeof(status));
    RtlInitUnicodeString(&valueName, L"DriverPtr");

#ifdef _WIN64
    ZwSetValueKey(key, &valueName, 0, REG_QWORD, &pointer, sizeof(pointer));
#else
    {
        ULONG truncated = (ULONG)pointer;
        ZwSetValueKey(key, &valueName, 0, REG_DWORD, &truncated, sizeof(truncated));
    }
#endif

    ZwClose(key);
}

NTSTATUS DriverEntry(PDRIVER_OBJECT driver, PUNICODE_STRING registryPath)
{
    UNICODE_STRING deviceName, symlinkName;
    NTSTATUS status;

    // Keeps the relocation anchor referenced and therefore in the image.
    g_RelocAnchor[0] = (PVOID)ArcticRelocAnchor;

    InitializeListHead(&gViews);
    ExInitializeFastMutex(&gViewLock);

    gDriverPtr = (ULONG_PTR)driver;
    Report(registryPath, 1, 0);
    DbgPrint("ArcticMapper: DriverEntry driver=%p\n", driver);

    RtlInitUnicodeString(&deviceName, ARCTIC_DEVICE_NAME);
    RtlInitUnicodeString(&symlinkName, ARCTIC_SYMLINK_NAME);

    // Kept so the dispatch path can beacon without a registry path of its own.
    // registryPath->Buffer is freed once DriverEntry returns, so the dispatch path
    // cannot hold a pointer to it. Take a private copy for the driver's lifetime.
    if (registryPath && registryPath->Buffer && registryPath->Length)
    {
        const USHORT bytes = (USHORT)(registryPath->Length + sizeof(WCHAR));
        gServiceKey.Buffer = ExAllocatePoolWithTag(NonPagedPool, bytes, ARCTIC_TAG);
        if (gServiceKey.Buffer)
        {
            RtlCopyMemory(gServiceKey.Buffer, registryPath->Buffer, registryPath->Length);
            gServiceKey.Buffer[registryPath->Length / sizeof(WCHAR)] = 0;
            gServiceKey.Length = registryPath->Length;
            gServiceKey.MaximumLength = bytes;
        }
    }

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
    driver->MajorFunction[IRP_MJ_CLEANUP] = DispatchCreateClose;
    driver->MajorFunction[IRP_MJ_CLOSE] = DispatchCreateClose;
    driver->MajorFunction[IRP_MJ_DEVICE_CONTROL] = DispatchDeviceControl;
    driver->DriverUnload = DriverUnload;

    Report(registryPath, 6, STATUS_SUCCESS);
    DbgPrint("ArcticMapper: DriverEntry ok\n");
    return STATUS_SUCCESS;
}