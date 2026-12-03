#include <ntddk.h>
#include <ntimage.h>
#include "ArcticMapper.h"

/* ntddk.h declares KeStackAttachProcess against PRKAPC_STATE but never defines
   either name. Supply them before the first use. Layout is byte-identical to
   wdm.h; the anonymous bitfield unions are flattened to plain bytes so this
   compiles in C mode. The guard keeps this working if the translation unit is
   ever switched to wdm.h or ntifs.h, which define all of it themselves. */
#if !defined(_WDM_) && !defined(_NTIFS_)
typedef struct _KAPC_STATE {
    LIST_ENTRY ApcListHead[2];
    struct _KPROCESS* Process;
    UCHAR InProgressFlags;
    BOOLEAN KernelApcPending;
    UCHAR UserApcPendingAll;
} KAPC_STATE, *PKAPC_STATE, *PRKAPC_STATE;

NTKERNELAPI
VOID KeStackAttachProcess(_Inout_ PEPROCESS Process, _Out_ PRKAPC_STATE ApcState);

NTKERNELAPI
VOID KeUnstackDetachProcess(_In_ PRKAPC_STATE ApcState);

NTSYSAPI NTSTATUS NTAPI RtlCreateUserThread(HANDLE ProcessHandle, PSECURITY_DESCRIPTOR SecurityDescriptor,
                                            BOOLEAN CreateSuspended, ULONG StackZeroBits, SIZE_T MaximumStackSize,
                                            SIZE_T InitialStackSize, PVOID StartAddress, PVOID StartParameter,
                                            PHANDLE ThreadHandle, PCLIENT_ID ClientId);

NTSYSAPI PVOID NTAPI PsGetThreadTeb(PKTHREAD Thread);

NTSYSAPI NTSTATUS NTAPI ZwWaitForSingleObject(HANDLE Handle, BOOLEAN Alertable, PLARGE_INTEGER Timeout);
NTSYSAPI NTSTATUS NTAPI ZwAllocateVirtualMemory(HANDLE ProcessHandle, PVOID* BaseAddress, ULONG_PTR ZeroBits,
                                                PSIZE_T RegionSize, ULONG AllocationType, ULONG Protect);
NTSYSAPI NTSTATUS NTAPI ZwFreeVirtualMemory(HANDLE ProcessHandle, PVOID* BaseAddress, PSIZE_T RegionSize,
                                            ULONG FreeType);
NTSYSAPI NTSTATUS NTAPI ZwQueryInformationThread(HANDLE ThreadHandle, ULONG ThreadInformationClass,
                                                 PVOID ThreadInformation, ULONG ThreadInformationLength,
                                                 PULONG ReturnLength);
NTSYSAPI NTSTATUS NTAPI ZwProtectVirtualMemory(HANDLE ProcessHandle, PVOID* BaseAddress, PSIZE_T RegionSize,
                                               ULONG NewProtect, PULONG OldProtect);
#endif

// Process access rights live in winnt.h, which ntddk.h does not include. Values are
// the documented user-mode ones; guard so a future include that does define them wins.
#ifndef PROCESS_CREATE_THREAD
#define PROCESS_CREATE_THREAD 0x0002
#endif
#ifndef PROCESS_VM_OPERATION
#define PROCESS_VM_OPERATION 0x0008
#endif
#ifndef PROCESS_VM_READ
#define PROCESS_VM_READ 0x0010
#endif
#ifndef PROCESS_VM_WRITE
#define PROCESS_VM_WRITE 0x0020
#endif
#ifndef PROCESS_QUERY_INFORMATION
#define PROCESS_QUERY_INFORMATION 0x0400
#endif
#ifndef SYNCHRONIZE
#define SYNCHRONIZE 0x00100000L
#endif
#ifndef FILE_ALL_ACCESS
#define FILE_ALL_ACCESS (STANDARD_RIGHTS_REQUIRED | SYNCHRONIZE | 0x1FF)
#endif

// Rights actually needed: read the export table, write the IAT, map the section,
// create the handshake thread, wait on it, shadow the TEB.
#define ARCTIC_PROCESS_RIGHTS                                                                                          \
    (PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ | PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION |   \
     SYNCHRONIZE)

#define ARCTIC_TAG 'cvAM'

// TEB is 0x1000-aligned and occupies two pages (TEB plus the TLS bitmap). Both are
// shadowed together so a loader that touches the bitmap does not walk off.
#define ARCTIC_TEB_SIZE 0x2000
#define ARCTIC_TEB_PEB 0x60 // TEB->ProcessEnvironmentBlock on x64

// Highest address a user-mode image base can occupy.
#define ARCTIC_MAX_USER_ADDR 0x00007FFFFFFFFFFFULL

#ifndef _WINNT_
typedef unsigned short WORD;
#endif

// ntddk.h has no THREAD_BASIC_INFORMATION; only ExitStatus is used here.
typedef struct _ARCTIC_THREAD_BASIC_INFORMATION {
    NTSTATUS ExitStatus;
    PVOID TebBaseAddress;
    CLIENT_ID ClientId;
    KAFFINITY AffinityMask;
    KPRIORITY Priority;
    KPRIORITY BasePriority;
} ARCTIC_THREAD_BASIC_INFORMATION;

typedef PVOID(NTAPI* PFN_PS_GET_PEB)(PEPROCESS);
typedef PVOID(NTAPI* PFN_PS_GET_WOW64)(PEPROCESS);
typedef NTSTATUS(NTAPI* PFN_LDR_LOAD_DLL)(PWSTR searchPath, PULONG flags, PUNICODE_STRING name, PVOID* base);

typedef struct _ARCTIC_VIEW {
    LIST_ENTRY Link;
    ULONG ProcessId;
    ULONG64 Base;
    PVOID Peb;
} ARCTIC_VIEW;

static PDEVICE_OBJECT gDevice;
static PFILE_OBJECT gDeviceFile; // only set when we took over an existing device
static ULONG_PTR gDriverPtr;
static LIST_ENTRY gViews;
static FAST_MUTEX gViewLock;

static KMUTEX gIoctlLock;
static HANDLE gReportKey;
static BOOLEAN gReportTried;

static PFN_PS_GET_PEB g_pfnGetPeb;
static PFN_PS_GET_WOW64 g_pfnWow64;
static UNICODE_STRING gServiceKey;
static ULONG gPrevStep;
static ULONG gSrc;
static ULONG gIdx;
static ULONG_PTR gMod;
static WCHAR gName[128];
static ULONG gDbg[12];
static WCHAR gFwd[160];
static WCHAR gFunc[128];

// Kept off the kernel stack: the dispatch frame is already the deepest in the driver
// and the build uses /Gs-, so a 522-byte array there is not free.
static WCHAR gPath[ARCTIC_MAX_PATH_CHARS + 1];

// ---------------------------------------------------------------------------
// Every reference in this file is RIP-relative, so the linker emits no .reloc
// section at all, while the header still advertises DYNAMIC_BASE. The kernel
// loader will not accept that combination. This table holds one absolute
// address so at least one relocation has to exist.
static VOID ArcticRelocAnchor(VOID) {}
PVOID g_RelocAnchor[1] = {(PVOID)ArcticRelocAnchor};

// ---------------------------------------------------------------------------
static PVOID GetPeb(PEPROCESS process) {
    if (!g_pfnGetPeb) {
        UNICODE_STRING name;
        RtlInitUnicodeString(&name, L"PsGetProcessPeb");
        g_pfnGetPeb = (PFN_PS_GET_PEB)MmGetSystemRoutineAddress(&name);
    }
    return g_pfnGetPeb ? g_pfnGetPeb(process) : NULL;
}

static BOOLEAN IsWow64(PEPROCESS process) {
    if (!g_pfnWow64) {
        UNICODE_STRING name;
        RtlInitUnicodeString(&name, L"PsGetProcessWow64Process");
        g_pfnWow64 = (PFN_PS_GET_WOW64)MmGetSystemRoutineAddress(&name);
    }
    return g_pfnWow64 && g_pfnWow64(process) != NULL;
}

// ---------------------------------------------------------------------------
static BOOLEAN HasLiveView(ULONG processId);
static PVOID LookupPebOf(ULONG processId);

static VOID TrackView(ULONG processId, ULONG64 base) {
    // Idempotent: a second success for a process must not leave a second entry, or
    // unmap can only ever clear one of them.
    if (HasLiveView(processId))
        return;

    ARCTIC_VIEW* view = ExAllocatePoolWithTag(NonPagedPool, sizeof(*view), ARCTIC_TAG);
    if (!view)
        return;

    view->ProcessId = processId;
    view->Base = base;
    view->Peb = LookupPebOf(processId);

    ExAcquireFastMutex(&gViewLock);
    InsertTailList(&gViews, &view->Link);
    ExReleaseFastMutex(&gViewLock);
}

// Keyed on the pid alone. The base is advisory: requiring it to match strands an
// entry for good whenever a caller passes a stale or wrong one.
static VOID UntrackView(ULONG processId) {
    LIST_ENTRY* it;

    ExAcquireFastMutex(&gViewLock);
    it = gViews.Flink;
    while (it != &gViews) {
        LIST_ENTRY* next = it->Flink;
        ARCTIC_VIEW* view = CONTAINING_RECORD(it, ARCTIC_VIEW, Link);
        if (view->ProcessId == processId) {
            RemoveEntryList(it);
            ExFreePoolWithTag(view, ARCTIC_TAG);
        }
        it = next;
    }
    ExReleaseFastMutex(&gViewLock);
}

// Resolves a pid to its PEB. NULL means the pid is gone.
static PVOID LookupPebOf(ULONG processId) {
    PEPROCESS process = NULL;
    PVOID peb = NULL;

    if (NT_SUCCESS(PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)processId, &process))) {
        peb = GetPeb(process);
        ObDereferenceObject(process);
    }
    return peb;
}

// One mapping per process, and only while that process is still the same one. A
// recycled pid resolves to a different PEB and a dead pid to nothing, so either way
// the stale entry is dropped here rather than blocking the new map. A second live map
// would install a second hook set and worker over the first, which unmap cannot reach.
static BOOLEAN HasLiveView(ULONG processId) {
    BOOLEAN found = FALSE;
    PVOID peb;
    LIST_ENTRY* it;

    peb = LookupPebOf(processId);

    ExAcquireFastMutex(&gViewLock);
    it = gViews.Flink;
    while (it != &gViews) {
        LIST_ENTRY* next = it->Flink;
        ARCTIC_VIEW* view = CONTAINING_RECORD(it, ARCTIC_VIEW, Link);
        if (view->ProcessId == processId) {
            // A NULL peb means the pid is gone, so nothing stored here can be live.
            if (peb && view->Peb == peb)
                found = TRUE;
            else {
                RemoveEntryList(it);
                ExFreePoolWithTag(view, ARCTIC_TAG);
            }
        }
        it = next;
    }
    ExReleaseFastMutex(&gViewLock);
    return found;
}

// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
static NTSTATUS AttachToProcess(HANDLE process, PEPROCESS* out, KAPC_STATE* apc) {
    NTSTATUS status = ObReferenceObjectByHandle(process, 0, *PsProcessType, KernelMode, (PVOID*)out, NULL);
    if (!NT_SUCCESS(status))
        return status;

    KeStackAttachProcess(*out, apc);
    return STATUS_SUCCESS;
}

static VOID DetachFromProcess(PEPROCESS process, KAPC_STATE* apc) {
    KeUnstackDetachProcess(apc);
    ObDereferenceObject(process);
}

// ---------------------------------------------------------------------------
// The current thread's TEB lives in the calling process and is not mapped once we
// are attached to the target, so every TEB read - ours and ntdll's - faults. Map a
// copy of it into the target at the same address: that address is free there, so the
// unchanged pointer becomes valid again and points at a TEB whose PEB field is the
// target's.
typedef struct _ARCTIC_TEB_SHADOW {
    PVOID Address;
    BOOLEAN Active;
} ARCTIC_TEB_SHADOW;

static NTSTATUS ShadowTeb(HANDLE process, PVOID peb, ARCTIC_TEB_SHADOW* shadow) {
    PVOID teb = PsGetThreadTeb(KeGetCurrentThread());
    NTSTATUS status;
    PVOID at;
    SIZE_T size = ARCTIC_TEB_SIZE;

    UNREFERENCED_PARAMETER(peb);

    shadow->Address = NULL;
    shadow->Active = FALSE;
    if (!teb)
        return STATUS_NOT_FOUND;

    at = teb;
    status = ZwAllocateVirtualMemory(process, &at, 0, &size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!NT_SUCCESS(status))
        return status;

    if (at != teb) {
        size = 0;
        ZwFreeVirtualMemory(process, &at, &size, MEM_RELEASE);
        return STATUS_CONFLICTING_ADDRESSES;
    }

    shadow->Address = teb;
    shadow->Active = TRUE;
    return STATUS_SUCCESS;
}

static VOID UnshadowTeb(HANDLE process, ARCTIC_TEB_SHADOW* shadow) {
    PVOID at;
    SIZE_T size = 0;

    if (!shadow->Active)
        return;
    at = shadow->Address;
    ZwFreeVirtualMemory(process, &at, &size, MEM_RELEASE);
    shadow->Active = FALSE;
}

// ---------------------------------------------------------------------------
// Caller must be attached.
static PVOID FindExport(PVOID image, const char* name) {
    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)image;
    const IMAGE_NT_HEADERS64* nt;
    const IMAGE_DATA_DIRECTORY* dir;
    const IMAGE_EXPORT_DIRECTORY* exports;
    const ULONG* names;
    const USHORT* ordinals;
    const ULONG* functions;
    ULONG size;

    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return NULL;
    if (dos->e_lfanew < 0 || dos->e_lfanew > 0x1000)
        return NULL;

    nt = (const IMAGE_NT_HEADERS64*)((const UCHAR*)image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return NULL;

    size = nt->OptionalHeader.SizeOfImage;
    if (!size)
        return NULL;

    dir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!dir->VirtualAddress || !dir->Size)
        return NULL;
    if (dir->VirtualAddress + dir->Size > size)
        return NULL;

    exports = (const IMAGE_EXPORT_DIRECTORY*)((const UCHAR*)image + dir->VirtualAddress);
    if (exports->AddressOfNames >= size || exports->AddressOfNameOrdinals >= size ||
        exports->AddressOfFunctions >= size)
        return NULL;

    names = (const ULONG*)((const UCHAR*)image + exports->AddressOfNames);
    ordinals = (const USHORT*)((const UCHAR*)image + exports->AddressOfNameOrdinals);
    functions = (const ULONG*)((const UCHAR*)image + exports->AddressOfFunctions);

    for (ULONG i = 0; i < exports->NumberOfNames; ++i) {
        const char* candidate;
        if (names[i] >= size)
            continue;
        candidate = (const char*)image + names[i];
        if (strcmp(candidate, name) == 0) {
            if (ordinals[i] >= exports->NumberOfFunctions)
                return NULL;
            if (functions[ordinals[i]] >= size)
                return NULL;
            return (UCHAR*)image + functions[ordinals[i]];
        }
    }
    return NULL;
}

// Called from the unmap and unload paths, where nothing above has a handler.
static PVOID FindExportSafe(PVOID image, const char* name) {
    __try {
        return FindExport(image, name);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return NULL;
    }
}

static WCHAR UpperW(WCHAR c) {
    return (c >= L'a' && c <= L'z') ? (WCHAR)(c - 32) : c;
}

// Caller must be attached.
static PVOID FindModuleByBaseDllName(PVOID peb, const char* name) {
    LIST_ENTRY* head;
    LIST_ENTRY* it;
    ULONG guard = 0;

    if (!peb)
        return NULL;

    {
        PVOID ldr = *(PVOID*)((PUCHAR)peb + 0x18);
        if (!ldr)
            return NULL;
        head = (LIST_ENTRY*)((PUCHAR)ldr + 0x10);
    }

    // A half-torn loader list can point at itself; cap the walk so a corrupt entry
    // returns NULL instead of spinning.
    for (it = head->Flink; it != head && it != NULL && guard < 4096; it = it->Flink, ++guard) {
        const UNICODE_STRING* baseName = (const UNICODE_STRING*)((PUCHAR)it + 0x58);
        const PVOID dllBase = *(PVOID*)((PUCHAR)it + 0x30);
        const WCHAR* wide = baseName->Buffer;
        const ULONG cch = baseName->Length / sizeof(WCHAR);
        ULONG n = 0;

        if (!wide || !dllBase)
            continue;

        // Length-bounded so an unterminated BaseDllName cannot run off the page.
        while (n < cch && name[n] && UpperW((WCHAR)(UCHAR)name[n]) == UpperW(wide[n]))
            ++n;
        if (n == cch && !name[n])
            return (PVOID)dllBase;
    }
    return NULL;
}

// A base below 4 GB in an x64 target is almost certainly the low half of a pointer
// that went through a DWORD somewhere. Recover the high half by matching the module
// list on the low 32 bits.
static PVOID RepairTruncatedBase(PVOID peb, ULONG64 candidate) {
    LIST_ENTRY* head;
    LIST_ENTRY* it;
    ULONG guard = 0;

    if (!peb || candidate >= 0x100000000ULL)
        return NULL;

    {
        PVOID ldr = *(PVOID*)((PUCHAR)peb + 0x18);
        if (!ldr)
            return NULL;
        head = (LIST_ENTRY*)((PUCHAR)ldr + 0x10);
    }

    for (it = head->Flink; it != head && it != NULL && guard < 4096; it = it->Flink, ++guard) {
        const PVOID dllBase = *(PVOID*)((PUCHAR)it + 0x30);
        if (dllBase && ((ULONG64)(ULONG_PTR)dllBase & 0xFFFFFFFFULL) == candidate &&
            (ULONG64)(ULONG_PTR)dllBase > 0xFFFFFFFFULL)
            return (PVOID)dllBase;
    }
    return NULL;
}

// Case-insensitive lookup in the loader-supplied forwarder table.
static PVOID LookupForwarder(const ARCTIC_FWD_ENTRY* fwds, ULONG fwdCount, const char* name) {
    for (ULONG i = 0; i < fwdCount; ++i) {
        const char* a = fwds[i].Name;
        const char* b = name;

        if (!fwds[i].Base)
            continue;
        while (*a && *b && UpperW((WCHAR)(UCHAR)*a) == UpperW((WCHAR)(UCHAR)*b)) {
            ++a;
            ++b;
        }
        if (!*a && !*b)
            return (PVOID)(ULONG_PTR)fwds[i].Base;
    }
    return NULL;
}

// ---------------------------------------------------------------------------
static VOID WidenAscii(const char* src, WCHAR* dst, ULONG cchMax) {
    ULONG i = 0;
    for (; src[i] && i + 1 < cchMax; ++i)
        dst[i] = (WCHAR)(UCHAR)src[i];
    dst[i] = 0;
}

static VOID Report(PCUNICODE_STRING keyPath, ULONG step, NTSTATUS status);

// Fallback for anything the loader did not hand us a base for. Caller must be
// attached. tebSnapshot was taken before the attach, because our own TEB address is
// not mapped in the target.
static PVOID LoadInTarget(HANDLE process, PVOID peb, const char* name, const UCHAR* tebSnapshot) {
    static WCHAR wide[128];
    UNICODE_STRING us;
    PVOID base = NULL;
    PVOID ntdll;
    PFN_LDR_LOAD_DLL load;
    ARCTIC_TEB_SHADOW shadow;
    ULONG flags = 0;
    SIZE_T copySize = ARCTIC_TEB_SIZE;
    NTSTATUS status;

    if (!peb)
        return NULL;

    ntdll = FindModuleByBaseDllName(peb, "ntdll.dll");
    if (!ntdll)
        return NULL;
    load = (PFN_LDR_LOAD_DLL)FindExport(ntdll, "LdrLoadDll");
    if (!load)
        return NULL;

    WidenAscii(name, wide, RTL_NUMBER_OF(wide));
    RtlInitUnicodeString(&us, wide);

    status = ShadowTeb(process, peb, &shadow);
    gDbg[10] = (ULONG)status;
    if (status == STATUS_CONFLICTING_ADDRESSES) {
        PVOID borrowBase = PsGetThreadTeb(KeGetCurrentThread());
        PVOID at = borrowBase;
        SIZE_T borrowSize = 0x2000;
        ULONG borrowOld = 0;

        if (!borrowBase)
            return NULL;

        // The borrow address is ours and unmapped in the target, so protecting
        // it first fails. Reserve, then protect.
        gDbg[10] =
            (ULONG)ZwAllocateVirtualMemory(process, &at, 0, &borrowSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!NT_SUCCESS(gDbg[10]) || at != borrowBase)
            return NULL;

        borrowSize = 0x2000;
        borrowOld = 0;
        if (!NT_SUCCESS(ZwProtectVirtualMemory(process, &at, &borrowSize, PAGE_READWRITE, &borrowOld)))
            return NULL;

        shadow.Address = borrowBase;
        shadow.Active = TRUE;
        copySize = 0x1000;
    } else if (!NT_SUCCESS(status)) {
        return NULL;
    }

    if (tebSnapshot)
        RtlCopyMemory(shadow.Address, tebSnapshot, copySize);
    *(PVOID*)((PUCHAR)shadow.Address + ARCTIC_TEB_PEB) = peb;

    status = load(NULL, &flags, &us, &base);
    gDbg[11] = (ULONG)status;
    if (!NT_SUCCESS(status))
        base = NULL;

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
static NTSTATUS ResolveInModule(HANDLE process, PVOID peb, PVOID module, ULONG imageSize, const char* name,
                                ULONG ordinal, BOOLEAN byOrdinal, ULONG depth, const UCHAR* tebSnapshot,
                                const ARCTIC_FWD_ENTRY* fwds, ULONG fwdCount, PVOID* out) {
    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)module;
    const IMAGE_NT_HEADERS64* nt;
    const IMAGE_DATA_DIRECTORY* dir;
    const IMAGE_EXPORT_DIRECTORY* exports;
    ULONG rva = 0;

    Report(&gServiceKey, 30, (NTSTATUS)depth);

    *out = NULL;
    if (depth > 8)
        return STATUS_TOO_MANY_LINKS;
    if (!imageSize)
        return STATUS_INVALID_IMAGE_FORMAT;

    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return STATUS_INVALID_IMAGE_FORMAT;
    if (dos->e_lfanew < 0 || dos->e_lfanew > 0x1000)
        return STATUS_INVALID_IMAGE_FORMAT;
    nt = (const IMAGE_NT_HEADERS64*)((const UCHAR*)module + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return STATUS_INVALID_IMAGE_FORMAT;
    Report(&gServiceKey, 31, 0);

    dir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!dir->VirtualAddress || !dir->Size)
        return STATUS_PROCEDURE_NOT_FOUND;
    if (dir->VirtualAddress + dir->Size > imageSize)
        return STATUS_INVALID_IMAGE_FORMAT;
    Report(&gServiceKey, 32, 0);

    exports = (const IMAGE_EXPORT_DIRECTORY*)((const UCHAR*)module + dir->VirtualAddress);
    if (exports->AddressOfNames >= imageSize || exports->AddressOfNameOrdinals >= imageSize ||
        exports->AddressOfFunctions >= imageSize)
        return STATUS_INVALID_IMAGE_FORMAT;
    Report(&gServiceKey, 33, 0);

    if (byOrdinal) {
        if (ordinal < exports->Base)
            return STATUS_PROCEDURE_NOT_FOUND;
        if (ordinal - exports->Base >= exports->NumberOfFunctions)
            return STATUS_PROCEDURE_NOT_FOUND;
        rva = ((const ULONG*)((const UCHAR*)module + exports->AddressOfFunctions))[ordinal - exports->Base];
    } else {
        const ULONG* names = (const ULONG*)((const UCHAR*)module + exports->AddressOfNames);
        const USHORT* ords = (const USHORT*)((const UCHAR*)module + exports->AddressOfNameOrdinals);
        const ULONG* funcs = (const ULONG*)((const UCHAR*)module + exports->AddressOfFunctions);
        BOOLEAN found = FALSE;

        for (ULONG i = 0; i < exports->NumberOfNames; ++i) {
            if (names[i] >= imageSize)
                continue;
            if (strcmp((const char*)module + names[i], name) != 0)
                continue;
            if (ords[i] >= exports->NumberOfFunctions)
                return STATUS_PROCEDURE_NOT_FOUND;
            rva = funcs[ords[i]];
            found = TRUE;
            break;
        }
        if (!found)
            return STATUS_PROCEDURE_NOT_FOUND;
    }

    gDbg[0] = imageSize;
    gDbg[1] = dir->VirtualAddress;
    gDbg[2] = dir->Size;
    gDbg[3] = rva;
    gDbg[4] = 0;

    Report(&gServiceKey, 34, (NTSTATUS)rva);

    if (!rva || rva >= imageSize)
        return STATUS_PROCEDURE_NOT_FOUND;

    Report(&gServiceKey, 38, 0);
    Report(&gServiceKey, 39, 0);

    if (rva >= dir->VirtualAddress && rva < dir->VirtualAddress + dir->Size) {
        const char* forward;
        const char* dot;
        static CHAR dllName[128];
        ULONG n = 0;
        PVOID next;
        BOOLEAN fwdOrdinal;
        ULONG fwdValue = 0;

        gDbg[4] = 1;
        forward = (const char*)module + rva;
        dot = forward;

        while (*dot && *dot != '.')
            ++dot;
        gDbg[4] = 3;
        Report(&gServiceKey, 40, 0);

        if (*dot != '.' || dot == forward)
            return STATUS_INVALID_IMAGE_FORMAT;

        for (; forward + n < dot; ++n) {
            if (n + 5 >= RTL_NUMBER_OF(dllName))
                return STATUS_BUFFER_TOO_SMALL;
            dllName[n] = forward[n];
        }

        if (n < 4 || _stricmp(dllName + n - 4, ".dll") != 0) {
            dllName[n++] = '.';
            dllName[n++] = 'd';
            dllName[n++] = 'l';
            dllName[n++] = 'l';
        }
        dllName[n] = 0;

        if (dot[1] == '#') {
            const char* digits = dot + 2;
            fwdOrdinal = TRUE;
            while (*digits >= '0' && *digits <= '9')
                fwdValue = fwdValue * 10 + (ULONG)(*digits++ - '0');
        } else {
            fwdOrdinal = FALSE;
        }

        WidenAscii(dllName, gFwd, RTL_NUMBER_OF(gFwd));
        if (fwdOrdinal) {
            WCHAR tmp[16];
            ULONG k = 1, v = fwdValue, d = 0;
            gFunc[0] = L'#';
            if (!v) {
                gFunc[k++] = L'0';
            } else {
                while (v) {
                    tmp[d++] = (WCHAR)(L'0' + (v % 10));
                    v /= 10;
                }
                while (d)
                    gFunc[k++] = tmp[--d];
            }
            gFunc[k] = 0;
        } else {
            WidenAscii(dot + 1, gFunc, RTL_NUMBER_OF(gFunc));
        }

        Report(&gServiceKey, 36, 0);

        next = LookupForwarder(fwds, fwdCount, dllName);
        gDbg[8] = (ULONG)(ULONG_PTR)next;
        if (!next) {
            next = FindModuleByBaseDllName(peb, dllName);
            if (!next) {
                next = LoadInTarget(process, peb, dllName, tebSnapshot);
                gDbg[9] = (ULONG)(ULONG_PTR)next;
            }
        }

        // kernel32 forwards apiset functions straight back to the apiset it was just
        // resolved from, so a table hit there re-enters the same module forever. The
        // real implementation lives in kernelbase.
        if (next && next == module) {
            PVOID kb = FindModuleByBaseDllName(peb, "kernelbase.dll");
            if (kb && kb != module)
                next = kb;
        }

        if (!next)
            return STATUS_DLL_NOT_FOUND;

        Report(&gServiceKey, 37, (NTSTATUS)(ULONG_PTR)next);

        {
            const IMAGE_DOS_HEADER* nd = (const IMAGE_DOS_HEADER*)next;
            const IMAGE_NT_HEADERS64* nn;
            ULONG nextSize = 0;
            if (nd->e_magic == IMAGE_DOS_SIGNATURE && nd->e_lfanew >= 0 && nd->e_lfanew <= 0x1000) {
                nn = (const IMAGE_NT_HEADERS64*)((const UCHAR*)next + nd->e_lfanew);
                if (nn->Signature == IMAGE_NT_SIGNATURE)
                    nextSize = nn->OptionalHeader.SizeOfImage;
            }
            if (!nextSize)
                return STATUS_INVALID_IMAGE_FORMAT;
            gDbg[9] = (ULONG)(ULONG_PTR)next;
            gDbg[10] = depth;
            gDbg[11] = (ULONG)(ULONG_PTR)module;

            return ResolveInModule(process, peb, next, nextSize, fwdOrdinal ? NULL : dot + 1, fwdValue, fwdOrdinal,
                                   depth + 1, tebSnapshot, fwds, fwdCount, out);
        }
    }

    gDbg[4] = 2;
    gDbg[5] = (ULONG)(ULONG_PTR)out;
    gDbg[6] = (ULONG)(ULONG_PTR)&rva;

    Report(&gServiceKey, 41, 0);

    *out = (UCHAR*)module + rva;

    Report(&gServiceKey, 42, 0);
    return STATUS_SUCCESS;
}

// Caller must be attached and the view must be writable.
static const struct {
    const char* from;
    const char* to;
} gApisetRedirects[] = {
    {"ext-ms-win-gdi-desktop-l1-1-0.dll", "gdi32full.dll"},
    {"SHUNIMPL.dll", "shcore.dll"},
};
static NTSTATUS ResolveImports(HANDLE process, PVOID image, ULONG imageSize, PVOID peb, const ULONG64* bases,
                               ULONG baseCount, const ARCTIC_FWD_ENTRY* fwds, ULONG fwdCount,
                               const UCHAR* tebSnapshot) {
    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)image;
    const IMAGE_NT_HEADERS64* nt;
    const IMAGE_DATA_DIRECTORY* dir;
    IMAGE_IMPORT_DESCRIPTOR* descriptor;
    ULONG index = 0;

    Report(&gServiceKey, 20, 0);

    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return STATUS_INVALID_IMAGE_FORMAT;

    nt = (const IMAGE_NT_HEADERS64*)((const UCHAR*)image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return STATUS_INVALID_IMAGE_FORMAT;

    dir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir->VirtualAddress)
        return STATUS_SUCCESS;
    if (dir->VirtualAddress + dir->Size > imageSize)
        return STATUS_INVALID_IMAGE_FORMAT;

    descriptor = (IMAGE_IMPORT_DESCRIPTOR*)((UCHAR*)image + dir->VirtualAddress);

    // Without a terminator this walks off the view.
    const ULONG maxDesc = dir->Size / sizeof(IMAGE_IMPORT_DESCRIPTOR);

    for (; descriptor->Name && index < maxDesc; ++descriptor, ++index) {
        const char* moduleName;
        PVOID module = NULL;
        const ULONG64* names;
        ULONG64* thunks;
        const IMAGE_DOS_HEADER* md;
        const IMAGE_NT_HEADERS64* mn;
        ULONG moduleSize;
        ULONG nameRva;
        ULONG source = 0;

        if (descriptor->Name >= imageSize)
            return STATUS_INVALID_IMAGE_FORMAT;
        moduleName = (const char*)image + descriptor->Name;

        gIdx = index;
        WidenAscii(moduleName, gName, RTL_NUMBER_OF(gName));

        Report(&gServiceKey, 21, (NTSTATUS)index);

        // A base handed over by the loader is only trusted if it could plausibly be
        // a user-mode image base; anything else falls through to the PEB walk.
        if (index < baseCount && bases[index]) {
            ULONG64 candidate = bases[index];

            if (candidate < 0x100000000ULL) {
                PVOID repaired = RepairTruncatedBase(peb, candidate);
                if (repaired)
                    candidate = (ULONG64)(ULONG_PTR)repaired;
            }
            if ((candidate & 0xFFF) == 0 && candidate < ARCTIC_MAX_USER_ADDR) {
                module = (PVOID)(ULONG_PTR)candidate;
                source = 1;
            }
        }
        for (ULONG r = 0; r < RTL_NUMBER_OF(gApisetRedirects); ++r) {
            if (_stricmp(moduleName, gApisetRedirects[r].from) == 0) {
                moduleName = gApisetRedirects[r].to;
                break;
            }
        }
        if (!module) {
            module = FindModuleByBaseDllName(peb, moduleName);
            if (module)
                source = 2;
        }
        if (!module) {
            module = LoadInTarget(process, peb, moduleName, tebSnapshot);
            if (module)
                source = 3;
        }
        if (!module)
            return STATUS_PROCEDURE_NOT_FOUND;

        gSrc = source;
        gMod = (ULONG_PTR)module;

        Report(&gServiceKey, 22, (NTSTATUS)(ULONG_PTR)module);
        Report(&gServiceKey, 25, (NTSTATUS)index);
        Report(&gServiceKey, 24, (NTSTATUS)source);

        // Validate the module headers once, here, so a bogus base fails as a status
        // instead of faulting on the first thunk.
        md = (const IMAGE_DOS_HEADER*)module;
        if (md->e_magic != IMAGE_DOS_SIGNATURE)
            return STATUS_INVALID_IMAGE_FORMAT;
        mn = (const IMAGE_NT_HEADERS64*)((const UCHAR*)module + md->e_lfanew);
        if (mn->Signature != IMAGE_NT_SIGNATURE)
            return STATUS_INVALID_IMAGE_FORMAT;
        moduleSize = mn->OptionalHeader.SizeOfImage;
        if (!moduleSize)
            return STATUS_INVALID_IMAGE_FORMAT;
        Report(&gServiceKey, 26, (NTSTATUS)moduleSize);

        // OriginalFirstThunk may be absent in bound/hand-built images; fall back to
        // FirstThunk, which still holds the names until we overwrite it.
        nameRva = descriptor->OriginalFirstThunk ? descriptor->OriginalFirstThunk : descriptor->FirstThunk;
        if (nameRva >= imageSize || descriptor->FirstThunk >= imageSize)
            return STATUS_INVALID_IMAGE_FORMAT;

        names = (const ULONG64*)((UCHAR*)image + nameRva);
        // 64-bit thunks. Writing these as ULONG truncated every pointer to its low
        // half, which is a low-memory address the target has nothing mapped at.
        thunks = (ULONG64*)((UCHAR*)image + descriptor->FirstThunk);
        Report(&gServiceKey, 27, (NTSTATUS)nameRva);

        {
            const ULONG_PTR end = (ULONG_PTR)image + imageSize;
            const ULONG_PTR namesStart = (ULONG_PTR)names;

            for (;; ++names, ++thunks) {
                PVOID function = NULL;
                NTSTATUS status;

                // Both arrays are bounded now; the name array previously was not, so
                // the loop condition itself could read past the view.
                if ((ULONG_PTR)names + sizeof(*names) > end)
                    return STATUS_INVALID_IMAGE_FORMAT;
                if (!*names)
                    break;
                if ((ULONG_PTR)thunks + sizeof(*thunks) > end)
                    return STATUS_INVALID_IMAGE_FORMAT;

                Report(&gServiceKey, 28, (NTSTATUS)(((ULONG_PTR)names - namesStart) / sizeof(*names)));

                if (*names & IMAGE_ORDINAL_FLAG64)
                    status = ResolveInModule(process, peb, module, moduleSize, NULL, (ULONG)(*names & 0xFFFF), TRUE, 0,
                                             tebSnapshot, fwds, fwdCount, &function);
                else {
                    const ULONG nameOffset = (ULONG)*names;
                    if (nameOffset >= imageSize)
                        return STATUS_INVALID_IMAGE_FORMAT;
                    status = ResolveInModule(process, peb, module, moduleSize,
                                             (const char*)image + nameOffset + sizeof(WORD), 0, FALSE, 0, tebSnapshot,
                                             fwds, fwdCount, &function);
                }

                gDbg[5] = (ULONG)(ULONG_PTR)thunks;
                gDbg[6] = (ULONG)(ULONG_PTR)function;
                Report(&gServiceKey, 43, status);

                if (!NT_SUCCESS(status))
                    return status;
                *thunks = (ULONG64)(ULONG_PTR)function;
                Report(&gServiceKey, 44, 0);
            }
        }
    }
    return STATUS_SUCCESS;
}

// ---------------------------------------------------------------------------
static NTSTATUS CallExport(HANDLE process, PVOID image, const char* name, ULONG timeoutMs);

static NTSTATUS MapDll(ULONG processId, PCWSTR pathChars, ULONG pathBytes, const ULONG64* bases, ULONG baseCount,
                       const ARCTIC_FWD_ENTRY* fwds, ULONG fwdCount, PARCTIC_MAP_RESPONSE response) {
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
    UCHAR* tebSnapshot = NULL;
    const IMAGE_DOS_HEADER* dos;
    const IMAGE_NT_HEADERS64* nt;

    if (!processId || !pathBytes)
        return STATUS_INVALID_PARAMETER;

    clientId.UniqueProcess = (HANDLE)(ULONG_PTR)processId;
    clientId.UniqueThread = NULL;
    InitializeObjectAttributes(&attributes, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);

    status = ZwOpenProcess(&process, ARCTIC_PROCESS_RIGHTS, &attributes, &clientId);
    if (!NT_SUCCESS(status))
        return status;
    Report(&gServiceKey, 10, status);

    // A 32-bit target needs a 32-bit image and vice versa.
    status = ObReferenceObjectByHandle(process, 0, *PsProcessType, KernelMode, (PVOID*)&target, NULL);
    if (!NT_SUCCESS(status))
        goto done;

    if (IsWow64(target)) {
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
    status = ZwCreateFile(&file, FILE_READ_DATA | FILE_EXECUTE | SYNCHRONIZE, &attributes, &ioStatus, NULL,
                          FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, FILE_OPEN,
                          FILE_NON_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0);
    if (!NT_SUCCESS(status))
        goto done;
    Report(&gServiceKey, 12, status);

    // PAGE_EXECUTE_READWRITE here, not PAGE_READONLY: an image section caps the view
    // at the section's own protection, so a read-only section yields a read-only
    // view and the first IAT write faults.
    status = ZwCreateSection(&section, SECTION_ALL_ACCESS, NULL, NULL, PAGE_EXECUTE_READWRITE, SEC_IMAGE, file);
    if (!NT_SUCCESS(status))
        goto done;
    Report(&gServiceKey, 13, status);

    status = ZwMapViewOfSection(section, process, &base, 0, 0, NULL, &viewSize, ViewUnmap, 0, PAGE_EXECUTE_READWRITE);
    if (!NT_SUCCESS(status))
        goto done;
    Report(&gServiceKey, 14, status);

    // Force the whole view writable. The section protection above is a cap, not a
    // guarantee, and the image's own section headers still mark .rdata read-only.
    {
        PVOID protBase = base;
        SIZE_T protSize = viewSize;
        ULONG oldProtect = 0;
        status = ZwProtectVirtualMemory(process, &protBase, &protSize, PAGE_EXECUTE_READWRITE, &oldProtect);
        gDbg[7] = (ULONG)status;
        Report(&gServiceKey, 45, status);
        if (!NT_SUCCESS(status))
            goto done;
    }

    // Must happen before the attach: afterwards our TEB address is not mapped in the
    // target, so reading it faults.
    tebSnapshot = ExAllocatePoolWithTag(NonPagedPool, ARCTIC_TEB_SIZE, ARCTIC_TAG);
    if (tebSnapshot) {
        PVOID teb = PsGetThreadTeb(KeGetCurrentThread());
        if (teb)
            RtlCopyMemory(tebSnapshot, teb, ARCTIC_TEB_SIZE);
        else {
            ExFreePoolWithTag(tebSnapshot, ARCTIC_TAG);
            tebSnapshot = NULL;
        }
    }

    status = AttachToProcess(process, &target, &apc);
    if (!NT_SUCCESS(status)) {
        ZwUnmapViewOfSection(process, base);
        goto done;
    }
    Report(&gServiceKey, 15, 0);

    // Everything below touches target memory through raw pointers. None of it has a
    // handler above it, so a single bad read here is a 0x3B bugcheck rather than a
    // failed IOCTL.
    __try {
        Report(&gServiceKey, 19, 0);

        dos = (const IMAGE_DOS_HEADER*)base;
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
            status = STATUS_INVALID_IMAGE_FORMAT;
        } else {
            nt = (const IMAGE_NT_HEADERS64*)((const UCHAR*)base + dos->e_lfanew);
            if (nt->Signature != IMAGE_NT_SIGNATURE) {
                status = STATUS_INVALID_IMAGE_FORMAT;
            } else {
                imageSize = nt->OptionalHeader.SizeOfImage;
                Report(&gServiceKey, 23, imageSize);
                status = ResolveImports(process, base, imageSize, GetPeb(target), bases, baseCount, fwds, fwdCount,
                                        tebSnapshot);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        status = GetExceptionCode();
        if (NT_SUCCESS(status))
            status = STATUS_UNSUCCESSFUL;
    }
    Report(&gServiceKey, 16, status);

    DetachFromProcess(target, &apc);
    target = NULL;

    if (!NT_SUCCESS(status)) {
        ZwUnmapViewOfSection(process, base);
        goto done;
    }

    // Nothing ran the entry point, so DllMain never ran. ArcticInit is the
    // replacement and does everything DllMain would have. Only an absent export is
    // tolerated, for an image that needs no init at all.
    __try {
        status = CallExport(process, base, "ArcticInit", 20000);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        status = GetExceptionCode();
        if (NT_SUCCESS(status))
            status = STATUS_UNSUCCESSFUL;
    }
    Report(&gServiceKey, 17, status);
    if (status == STATUS_PROCEDURE_NOT_FOUND)
        status = STATUS_SUCCESS;

    if (!NT_SUCCESS(status)) {
        // A timeout leaves the worker inside the image; hand the base back.
        if (status != STATUS_TIMEOUT) {
            __try {
                ZwUnmapViewOfSection(process, base);
            } __except (EXCEPTION_EXECUTE_HANDLER) {
            }
        } else {
            response->Base = (ULONG64)base;
            response->MappedSize = (ULONG)viewSize;
        }
        goto done;
    }

    Report(&gServiceKey, 18, 0);
    response->Base = (ULONG64)base;
    response->MappedSize = (ULONG)viewSize;

done:
    if (tebSnapshot)
        ExFreePoolWithTag(tebSnapshot, ARCTIC_TAG);
    if (target)
        ObDereferenceObject(target);
    if (section)
        ZwClose(section);
    if (file)
        ZwClose(file);
    if (process)
        ZwClose(process);
    return status;
}

// ---------------------------------------------------------------------------
// Runs an export in the target and waits for it to return. This is how the worker is
// told to stop, and the wait is what makes the unmap safe.
static NTSTATUS CallExport(HANDLE process, PVOID image, const char* name, ULONG timeoutMs) {
    NTSTATUS status;
    PEPROCESS target = NULL;
    KAPC_STATE apc;
    PVOID function;
    HANDLE thread = NULL;
    LARGE_INTEGER timeout;

    status = AttachToProcess(process, &target, &apc);
    if (!NT_SUCCESS(status))
        return status;

    function = FindExportSafe(image, name);
    DetachFromProcess(target, &apc);
    if (!function)
        return STATUS_PROCEDURE_NOT_FOUND;

    status = RtlCreateUserThread(process, NULL, FALSE, 0, 0, 0, function, image, &thread, NULL);
    if (!NT_SUCCESS(status))
        return status;

    timeout.QuadPart = -10000LL * timeoutMs;
    status = ZwWaitForSingleObject(thread, TRUE, &timeout);

    // A thread that ran to completion still reports success from the wait, so the
    // exit status is what distinguishes a clean return from a faulted or failed one.
    if (NT_SUCCESS(status)) {
        ARCTIC_THREAD_BASIC_INFORMATION info;
        ULONG got = 0;
        NTSTATUS queried = ZwQueryInformationThread(thread, ThreadBasicInformation, &info, sizeof(info), &got);
        if (NT_SUCCESS(queried)) {
            const ULONG code = (ULONG)info.ExitStatus;
            status = (code >= 0xC0000000UL && code < 0xD0000000UL) ? info.ExitStatus : STATUS_SUCCESS;
        }
    }

    ZwClose(thread);

    // A timeout means the worker is still inside the image, so the caller must not
    // unmap yet.
    return status;
}

// ---------------------------------------------------------------------------
static NTSTATUS UnmapDll(ULONG processId, ULONG64 base) {
    NTSTATUS status;
    HANDLE process = NULL;
    OBJECT_ATTRIBUTES attributes;
    CLIENT_ID clientId;
    NTSTATUS stopStatus = 0;

    if (!processId || !base)
        return STATUS_INVALID_PARAMETER;

    clientId.UniqueProcess = (HANDLE)(ULONG_PTR)processId;
    clientId.UniqueThread = NULL;
    InitializeObjectAttributes(&attributes, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);

    status = ZwOpenProcess(&process, ARCTIC_PROCESS_RIGHTS, &attributes, &clientId);
    if (!NT_SUCCESS(status))
        return status;
    Report(&gServiceKey, 50, status);

    // Every step below walks user memory; the base may already be gone.
    __try {
        // Stop the worker and let it leave the image before the view goes. A missing
        // ArcticInit/ArcticStop is tolerated: the image may need no init at all.
        status = CallExport(process, (PVOID)base, "ArcticStop", 5000);
        stopStatus = status;
        if (status == STATUS_PROCEDURE_NOT_FOUND)
            status = STATUS_SUCCESS;
        Report(&gServiceKey, 51, status);

        if (NT_SUCCESS(status)) {
            status = CallExport(process, (PVOID)base, "ArcticWaitIdle", 30000);
            if (status == STATUS_PROCEDURE_NOT_FOUND)
                status = STATUS_SUCCESS;
            Report(&gServiceKey, 52, status);
        }

        if (NT_SUCCESS(status)) {
            status = CallExport(process, (PVOID)base, "ArcticDetach", 15000);
            if (status == STATUS_PROCEDURE_NOT_FOUND)
                status = STATUS_SUCCESS;
            Report(&gServiceKey, 53, status);
        }

        if (NT_SUCCESS(status)) {
            LARGE_INTEGER delay;
            delay.QuadPart = -2000 * 10000LL;
            KeDelayExecutionThread(KernelMode, FALSE, &delay);
        }

    } __except (EXCEPTION_EXECUTE_HANDLER) {
        status = GetExceptionCode();
        if (NT_SUCCESS(status))
            status = STATUS_UNSUCCESSFUL;
        Report(&gServiceKey, 55, status);
    }

    Report(&gServiceKey, 60, stopStatus);

    if (NT_SUCCESS(status)) {
        status = ZwUnmapViewOfSection(process, (PVOID)base);
        Report(&gServiceKey, 54, status);
    }

    ZwClose(process);
    return status;
}

// ---------------------------------------------------------------------------
// Shared by DriverUnload and IOCTL_ARCTIC_UNLOAD. Idempotent: every step checks for
// its own state, because a second unload through a still-open handle is expected
// under a manual mapper.
static VOID ArcticTeardown(VOID) {
    UNICODE_STRING name;

    // Popped under the lock, unmapped outside it: UnmapDll blocks for seconds.
    for (;;) {
        ARCTIC_VIEW* view;

        ExAcquireFastMutex(&gViewLock);
        if (IsListEmpty(&gViews)) {
            ExReleaseFastMutex(&gViewLock);
            break;
        }
        view = CONTAINING_RECORD(RemoveHeadList(&gViews), ARCTIC_VIEW, Link);
        ExReleaseFastMutex(&gViewLock);

        __try {
            UnmapDll(view->ProcessId, view->Base);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
        ExFreePoolWithTag(view, ARCTIC_TAG);
    }

    RtlInitUnicodeString(&name, ARCTIC_SYMLINK_NAME);
    IoDeleteSymbolicLink(&name);

    // Device first, then the file object: the object must still be valid when it is
    // marked for deletion, and the file object is the reference keeping it alive.
    if (gDevice) {
        IoDeleteDevice(gDevice);
        gDevice = NULL;
    }
    if (gDeviceFile) {
        ObDereferenceObject(gDeviceFile);
        gDeviceFile = NULL;
    }

    if (gReportKey) {
        ZwClose(gReportKey);
        gReportKey = NULL;
    }

    if (gServiceKey.Buffer) {
        ExFreePoolWithTag(gServiceKey.Buffer, ARCTIC_TAG);
        gServiceKey.Buffer = NULL;
        gServiceKey.Length = 0;
        gServiceKey.MaximumLength = 0;
    }
}

static VOID DriverUnload(PDRIVER_OBJECT driver) {
    UNREFERENCED_PARAMETER(driver);
    ArcticTeardown();
}

// ---------------------------------------------------------------------------
static NTSTATUS DispatchCreateClose(PDEVICE_OBJECT device, PIRP irp) {
    UNREFERENCED_PARAMETER(device);
    irp->IoStatus.Status = STATUS_SUCCESS;
    irp->IoStatus.Information = 0;
    IoCompleteRequest(irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

static NTSTATUS DispatchDeviceControl(PDEVICE_OBJECT device, PIRP irp) {
    UNREFERENCED_PARAMETER(device);

    PIO_STACK_LOCATION stack = IoGetCurrentIrpStackLocation(irp);
    PVOID input = irp->AssociatedIrp.SystemBuffer;
    const ULONG inputLength = stack->Parameters.DeviceIoControl.InputBufferLength;
    const ULONG outputLength = stack->Parameters.DeviceIoControl.OutputBufferLength;
    NTSTATUS status = STATUS_INVALID_DEVICE_REQUEST;
    ULONG information = 0;

    Report(&gServiceKey, 7, (NTSTATUS)inputLength);

    // gPath, gName, gFwd, gFunc and gDbg are single-copy.
    KeWaitForMutexObject(&gIoctlLock, Executive, KernelMode, FALSE, NULL);
    __try {
        switch (stack->Parameters.DeviceIoControl.IoControlCode) {
        case IOCTL_ARCTIC_MAP: {
            if (!input || inputLength < sizeof(ARCTIC_MAP_REQUEST)) {
                status = STATUS_BUFFER_TOO_SMALL;
                break;
            }
            // The response shares the input buffer, so the request-size check above has
            // to cover it too. Keep both explicit in case the response grows.
            if (inputLength < sizeof(ARCTIC_MAP_RESPONSE)) {
                status = STATUS_BUFFER_TOO_SMALL;
                break;
            }
            if (outputLength < sizeof(ARCTIC_MAP_RESPONSE)) {
                status = STATUS_BUFFER_TOO_SMALL;
                break;
            }

            PARCTIC_MAP_REQUEST request = (PARCTIC_MAP_REQUEST)input;
            ARCTIC_MAP_RESPONSE response = {0};

            ULONG baseCount = request->BaseCount;
            if (baseCount > ARCTIC_MAX_BASES)
                baseCount = ARCTIC_MAX_BASES;

            ULONG fwdCount = request->FwdCount;
            if (fwdCount > ARCTIC_MAX_FWD)
                fwdCount = ARCTIC_MAX_FWD;

            const ULONG header = sizeof(ARCTIC_MAP_REQUEST);
            const ULONG basesBytes = baseCount * sizeof(ULONG64);
            const ULONG fwdsBytes = fwdCount * sizeof(ARCTIC_FWD_ENTRY);
            if (inputLength < header + basesBytes + fwdsBytes) {
                status = STATUS_BUFFER_TOO_SMALL;
                break;
            }

            // Copy the path out before anything writes over the shared buffer, and never
            // read past the bytes the caller actually supplied.
            const ULONG available = (inputLength - header - basesBytes - fwdsBytes) / sizeof(WCHAR);
            ULONG chars = request->PathChars / sizeof(WCHAR);

            if (chars > ARCTIC_MAX_PATH_CHARS)
                chars = ARCTIC_MAX_PATH_CHARS;
            if (chars > available)
                chars = available;
            if (!chars) {
                status = STATUS_BUFFER_TOO_SMALL;
                break;
            }

            const WCHAR* pathSrc = (const WCHAR*)((const UCHAR*)input + header + basesBytes + fwdsBytes);
            RtlCopyMemory(gPath, pathSrc, chars * sizeof(WCHAR));
            gPath[chars] = 0;

            if (HasLiveView(request->ProcessId)) {
                // Severity 3, so the IRP fails. The response has to be written anyway or
                // the client sees a zeroed Status and cannot tell this from success.
                response.Status = STATUS_ALREADY_COMMITTED;
                RtlCopyMemory(input, &response, sizeof(response));
                information = sizeof(response);
                status = STATUS_ALREADY_COMMITTED;
                break;
            }

            Report(&gServiceKey, 9, (NTSTATUS)baseCount);

            response.Status = MapDll(
                request->ProcessId, gPath, chars * sizeof(WCHAR), (const ULONG64*)((const UCHAR*)input + header),
                baseCount, (const ARCTIC_FWD_ENTRY*)((const UCHAR*)input + header + basesBytes), fwdCount, &response);

            if (NT_SUCCESS(response.Status))
                TrackView(request->ProcessId, response.Base);

            RtlCopyMemory(input, &response, sizeof(response));
            status = response.Status;
            information = sizeof(response);
            break;
        }

        case IOCTL_ARCTIC_UNMAP: {
            if (!input || inputLength < sizeof(ARCTIC_UNMAP_REQUEST)) {
                status = STATUS_BUFFER_TOO_SMALL;
                break;
            }

            PARCTIC_UNMAP_REQUEST request = (PARCTIC_UNMAP_REQUEST)input;
            status = UnmapDll(request->ProcessId, request->Base);
            if (NT_SUCCESS(status))
                UntrackView(request->ProcessId);
            break;
        }

        case IOCTL_ARCTIC_UNLOAD: {
            ARCTIC_MAP_RESPONSE response = {0};

            // The response is written back so the client can tell a failed teardown from
            // a successful one; without it Status reads as zero either way.
            if (!input || outputLength < sizeof(response)) {
                status = STATUS_BUFFER_TOO_SMALL;
                break;
            }

            Report(&gServiceKey, 70, 0);
            ArcticTeardown();
            RtlCopyMemory(input, &response, sizeof(response));
            information = sizeof(response);
            status = STATUS_SUCCESS;
            break;
        }

        default:
            break;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        status = GetExceptionCode();
        if (NT_SUCCESS(status))
            status = STATUS_UNSUCCESSFUL;
        information = 0;
    }
    KeReleaseMutex(&gIoctlLock, FALSE);

    irp->IoStatus.Status = status;
    irp->IoStatus.Information = information;
    IoCompleteRequest(irp, IO_NO_INCREMENT);
    return status;
}

// ---------------------------------------------------------------------------
static VOID Report(PCUNICODE_STRING keyPath, ULONG step, NTSTATUS status) {
    HANDLE key;

    if (KeGetCurrentIrql() != PASSIVE_LEVEL)
        return;
    OBJECT_ATTRIBUTES attributes;
    UNICODE_STRING valueName;
    ULONG_PTR pointer = gDriverPtr;

    if (!keyPath || !keyPath->Buffer)
        return;

    if (!gReportKey && !gReportTried) {
        // Create rather than open: under a manual mapper the service key may not
        // exist, and this is the only place the fallback key gets made.
        ULONG disposition = 0;
        NTSTATUS keyStatus;

        gReportTried = TRUE;
        InitializeObjectAttributes(&attributes, (PUNICODE_STRING)keyPath, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE,
                                   NULL, NULL);
        keyStatus =
            ZwCreateKey(&gReportKey, KEY_SET_VALUE, &attributes, 0, NULL, REG_OPTION_NON_VOLATILE, &disposition);
        if (!NT_SUCCESS(keyStatus)) {
            // The Services hive can refuse a create from a mapped driver. A volatile
            // key under Control at least gives one boot of diagnostics.
            UNICODE_STRING fallback;
            RtlInitUnicodeString(&fallback, ARCTIC_FALLBACK_KEY_NAME);
            InitializeObjectAttributes(&attributes, &fallback, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
            keyStatus =
                ZwCreateKey(&gReportKey, KEY_SET_VALUE, &attributes, 0, NULL, REG_OPTION_VOLATILE, &disposition);
        }
        if (!NT_SUCCESS(keyStatus))
            gReportKey = NULL;
        DbgPrint("ArcticMapper: report key status 0x%08X\n", keyStatus);
    }

    key = gReportKey;
    if (!key)
        return;

    RtlInitUnicodeString(&valueName, L"Prev");
    ZwSetValueKey(key, &valueName, 0, REG_DWORD, &gPrevStep, sizeof(gPrevStep));
    gPrevStep = step;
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

    // Durable copies of the resolution state: Status is overwritten by the exception
    // code, so it cannot carry the source on its own.
    RtlInitUnicodeString(&valueName, L"Src");
    ZwSetValueKey(key, &valueName, 0, REG_DWORD, &gSrc, sizeof(gSrc));
    RtlInitUnicodeString(&valueName, L"Idx");
    ZwSetValueKey(key, &valueName, 0, REG_DWORD, &gIdx, sizeof(gIdx));
    RtlInitUnicodeString(&valueName, L"Mod");
#ifdef _WIN64
    ZwSetValueKey(key, &valueName, 0, REG_QWORD, &gMod, sizeof(gMod));
#else
    {
        ULONG truncatedMod = (ULONG)gMod;
        ZwSetValueKey(key, &valueName, 0, REG_DWORD, &truncatedMod, sizeof(truncatedMod));
    }
#endif

    RtlInitUnicodeString(&valueName, L"D0");
    ZwSetValueKey(key, &valueName, 0, REG_DWORD, &gDbg[0], sizeof(ULONG));
    RtlInitUnicodeString(&valueName, L"D1");
    ZwSetValueKey(key, &valueName, 0, REG_DWORD, &gDbg[1], sizeof(ULONG));
    RtlInitUnicodeString(&valueName, L"D2");
    ZwSetValueKey(key, &valueName, 0, REG_DWORD, &gDbg[2], sizeof(ULONG));
    RtlInitUnicodeString(&valueName, L"D3");
    ZwSetValueKey(key, &valueName, 0, REG_DWORD, &gDbg[3], sizeof(ULONG));
    RtlInitUnicodeString(&valueName, L"D4");
    ZwSetValueKey(key, &valueName, 0, REG_DWORD, &gDbg[4], sizeof(ULONG));
    RtlInitUnicodeString(&valueName, L"D5");
    ZwSetValueKey(key, &valueName, 0, REG_DWORD, &gDbg[5], sizeof(ULONG));
    RtlInitUnicodeString(&valueName, L"D6");
    ZwSetValueKey(key, &valueName, 0, REG_DWORD, &gDbg[6], sizeof(ULONG));
    RtlInitUnicodeString(&valueName, L"D7");
    ZwSetValueKey(key, &valueName, 0, REG_DWORD, &gDbg[7], sizeof(ULONG));
    RtlInitUnicodeString(&valueName, L"D8");
    ZwSetValueKey(key, &valueName, 0, REG_DWORD, &gDbg[8], sizeof(ULONG));
    RtlInitUnicodeString(&valueName, L"D9");
    ZwSetValueKey(key, &valueName, 0, REG_DWORD, &gDbg[9], sizeof(ULONG));
    RtlInitUnicodeString(&valueName, L"D10");
    ZwSetValueKey(key, &valueName, 0, REG_DWORD, &gDbg[10], sizeof(ULONG));
    RtlInitUnicodeString(&valueName, L"D11");
    ZwSetValueKey(key, &valueName, 0, REG_DWORD, &gDbg[11], sizeof(ULONG));
    RtlInitUnicodeString(&valueName, L"Fwd");
    ZwSetValueKey(key, &valueName, 0, REG_SZ, gFwd, (ULONG)(wcslen(gFwd) + 1) * sizeof(WCHAR));
    RtlInitUnicodeString(&valueName, L"Func");
    ZwSetValueKey(key, &valueName, 0, REG_SZ, gFunc, (ULONG)(wcslen(gFunc) + 1) * sizeof(WCHAR));
    RtlInitUnicodeString(&valueName, L"Name");
    ZwSetValueKey(key, &valueName, 0, REG_SZ, gName, (ULONG)(wcslen(gName) + 1) * sizeof(WCHAR));
}

NTSTATUS DriverEntry(PDRIVER_OBJECT driver, PUNICODE_STRING registryPath) {
    UNICODE_STRING deviceName, symlinkName;
    NTSTATUS status;

    // Keeps the relocation anchor referenced and therefore in the image.
    g_RelocAnchor[0] = (PVOID)ArcticRelocAnchor;

    InitializeListHead(&gViews);
    ExInitializeFastMutex(&gViewLock);
    KeInitializeMutex(&gIoctlLock, 0);

    gDriverPtr = (ULONG_PTR)driver;
    gName[0] = 0;

    // A manual mapper passes either NULL or a path that is not a live key. Take a
    // private copy when it is usable, otherwise point the diagnostics at a key we
    // own - Report() creates it on first use.
    {
        UNICODE_STRING src;
        USHORT bytes;

        if (registryPath && registryPath->Buffer && registryPath->Length)
            src = *registryPath;
        else
            RtlInitUnicodeString(&src, ARCTIC_SERVICE_KEY_NAME);

        bytes = (USHORT)(src.Length + sizeof(WCHAR));
        gServiceKey.Buffer = ExAllocatePoolWithTag(NonPagedPool, bytes, ARCTIC_TAG);
        if (gServiceKey.Buffer) {
            RtlCopyMemory(gServiceKey.Buffer, src.Buffer, src.Length);
            gServiceKey.Buffer[src.Length / sizeof(WCHAR)] = 0;
            gServiceKey.Length = src.Length;
            gServiceKey.MaximumLength = bytes;
        }
    }

    Report(&gServiceKey, 1, 0);
    DbgPrint("ArcticMapper: DriverEntry driver=%p\n", driver);

    RtlInitUnicodeString(&deviceName, ARCTIC_DEVICE_NAME);
    RtlInitUnicodeString(&symlinkName, ARCTIC_SYMLINK_NAME);

    Report(&gServiceKey, 2, 0);
    status = IoCreateDevice(driver, 0, &deviceName, FILE_DEVICE_UNKNOWN, 0, FALSE, &gDevice);
    Report(&gServiceKey, 3, status);

    if (status == STATUS_OBJECT_NAME_COLLISION) {
        // Nothing unloads us under a manual mapper, so a previous mapping's device
        // can still be sitting here. Take it over: the dispatch table it currently
        // points at belongs to the previous build.
        PDEVICE_OBJECT existing = NULL;

        status = IoGetDeviceObjectPointer(&deviceName, FILE_ALL_ACCESS, &gDeviceFile, &existing);
        Report(&gServiceKey, 30, status);
        if (!NT_SUCCESS(status))
            return status;

        existing->DriverObject = driver;
        existing->Flags |= DO_BUFFERED_IO;
        existing->Flags &= ~DO_DEVICE_INITIALIZING;
        gDevice = existing;

        // The link is normally still present. Recreate it if a previous teardown died
        // between the two deletes, and tolerate it if it is already there.
        status = IoCreateSymbolicLink(&symlinkName, &deviceName);
        if (!NT_SUCCESS(status) && status != STATUS_OBJECT_NAME_COLLISION)
            status = STATUS_SUCCESS;

        goto deviceReady;
    }

    if (!NT_SUCCESS(status))
        return status;

    gDevice->Flags |= DO_BUFFERED_IO;
    gDevice->Flags &= ~DO_DEVICE_INITIALIZING;

    Report(&gServiceKey, 4, 0);
    status = IoCreateSymbolicLink(&symlinkName, &deviceName);
    Report(&gServiceKey, 5, status);
    if (!NT_SUCCESS(status) && status != STATUS_OBJECT_NAME_COLLISION) {
        IoDeleteDevice(gDevice);
        gDevice = NULL;
        return status;
    }

deviceReady:
    driver->MajorFunction[IRP_MJ_CREATE] = DispatchCreateClose;
    driver->MajorFunction[IRP_MJ_CLEANUP] = DispatchCreateClose;
    driver->MajorFunction[IRP_MJ_CLOSE] = DispatchCreateClose;
    driver->MajorFunction[IRP_MJ_DEVICE_CONTROL] = DispatchDeviceControl;
    driver->DriverUnload = DriverUnload;

    Report(&gServiceKey, 6, STATUS_SUCCESS);
    DbgPrint("ArcticMapper: DriverEntry ok\n");
    return STATUS_SUCCESS;
}