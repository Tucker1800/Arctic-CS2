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

NTKERNELAPI VOID KeStackAttachProcess(_Inout_ PEPROCESS Process, _Out_ PRKAPC_STATE ApcState);
NTKERNELAPI VOID KeUnstackDetachProcess(_In_ PRKAPC_STATE ApcState);

NTSYSAPI NTSTATUS NTAPI RtlCreateUserThread(HANDLE ProcessHandle, PSECURITY_DESCRIPTOR SecurityDescriptor,
                                            BOOLEAN CreateSuspended, ULONG StackZeroBits, SIZE_T MaximumStackSize,
                                            SIZE_T InitialStackSize, PVOID StartAddress, PVOID StartParameter,
                                            PHANDLE ThreadHandle, PCLIENT_ID ClientId);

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
/* ZwReadVirtualMemory / ZwWriteVirtualMemory deliberately NOT declared here:
   ntoskrnl.exe exports both, but ntoskrnl.lib carries no import stub for them,
   so a static NTSYSAPI reference cannot link. They are resolved by name in
   ResolveVmRoutines below instead. */
#endif

// Process access rights live in winnt.h, which ntddk.h does not include.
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

#define ARCTIC_PROCESS_RIGHTS                                                                                          \
    (PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ | PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION |   \
     SYNCHRONIZE)

#define ARCTIC_TAG 'cvAM'
#define ARCTIC_MAX_USER_ADDR 0x00007FFFFFFFFFFFULL
#define ARCTIC_EXPORT_NAME_MAX 128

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
typedef VOID(NTAPI* PFN_USER_START)(PVOID);

// Cached export addresses. The shim erases its own headers after attaching, which
// removes IMAGE_NT_HEADERS - and therefore the export directory - from the target.
// Resolving ArcticStop / ArcticWaitIdle / ArcticDetach after that point fails with
// STATUS_PROCEDURE_NOT_FOUND, which the unmap path treats as "no shutdown needed".
// The overlay thread is then still executing inside the image when it is unmapped.
// These are resolved once, before the entry point runs, and reused.
typedef struct _ARCTIC_VIEW {
    LIST_ENTRY Link;
    ULONG ProcessId;
    ULONG64 Base;
    PVOID Peb;
    ULONG64 FnStop;
    ULONG64 FnWaitIdle;
    ULONG64 FnDetach;
} ARCTIC_VIEW;

static PDEVICE_OBJECT gDevice;
static PFILE_OBJECT gDeviceFile; // only set when we took over an existing device
static ULONG_PTR gDriverPtr;
static LIST_ENTRY gViews;
static FAST_MUTEX gViewLock;

static KMUTEX gIoctlLock;
static HANDLE gReportKey;
static BOOLEAN gReportTried;
// Off by default: one Report per thunk is ~3 registry writes per import, and the
// whole map path runs attached to the target. Milestones and failures always land;
// the D0..D11 dump only with this set.
static BOOLEAN gVerbose = FALSE;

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

// Kept off the kernel stack: the dispatch frame is already the deepest in the
// driver and the build uses /Gs-.
static WCHAR gPath[ARCTIC_MAX_PATH_CHARS + 1];

// ---------------------------------------------------------------------------
// Every reference in this file is RIP-relative, so the linker emits no .reloc
// section at all, while the header still advertises DYNAMIC_BASE. The kernel
// loader will not accept that combination. This table holds one absolute
// address so at least one relocation has to exist.
static VOID ArcticRelocAnchor(VOID) {}
PVOID g_RelocAnchor[1] = {(PVOID)ArcticRelocAnchor};

// ---------------------------------------------------------------------------
// Fault-tolerant reads. Every pointer in the PEB walk and every image table read
// goes through these, so a stale or malformed pointer becomes FALSE instead of a
// 0x3B bugcheck.
static BOOLEAN SafeRead(PVOID dst, const VOID* src, SIZE_T len) {
    if (!dst || !src || !len)
        return FALSE;
    __try {
        ProbeForRead((PVOID)src, len, 1);
        RtlCopyMemory(dst, src, len);
        return TRUE;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return FALSE;
    }
}

static BOOLEAN SafePtr(const VOID* at, PVOID* out) {
    return at && out && SafeRead(out, at, sizeof(PVOID));
}

static BOOLEAN AsciiEqualNoCase(const char* a, const char* b) {
    if (!a || !b)
        return FALSE;
    while (*a && *b) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z')
            x = (char)(x + 32);
        if (y >= 'A' && y <= 'Z')
            y = (char)(y + 32);
        if (x != y)
            return FALSE;
        ++a;
        ++b;
    }
    return *a == *b;
}

// Bounded export-name compare: an unterminated name in the table cannot run past
// the view.
static BOOLEAN NameAtEquals(const UCHAR* image, ULONG imageSize, ULONG offset, const char* want) {
    ULONG i = 0;
    if (!image || !want || offset >= imageSize)
        return FALSE;
    for (;;) {
        char a;
        if (offset + i >= imageSize)
            return FALSE;
        a = (char)image[offset + i];
        if (a != want[i])
            return FALSE;
        if (!a)
            return TRUE;
        ++i;
    }
}

// Copies a NUL-terminated name out of the image into a local buffer, bounded by
// both the buffer and the image. Used before any string compare.
static BOOLEAN CopyNameAt(const UCHAR* image, ULONG imageSize, ULONG offset, char* out, ULONG cchOut) {
    ULONG i = 0;
    if (!image || !out || !cchOut || offset >= imageSize)
        return FALSE;
    while (i + 1 < cchOut && offset + i < imageSize) {
        out[i] = (char)image[offset + i];
        if (!out[i])
            return TRUE;
        ++i;
    }
    out[i] = 0;
    return TRUE;
}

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

static VOID TrackViewFull(ULONG processId, ULONG64 base, ULONG64 fnStop, ULONG64 fnWaitIdle, ULONG64 fnDetach) {
    ARCTIC_VIEW* view;

// A second successful map for one process would install a second hook set and
// worker over the first, which unmap cannot reach. Replace the record.
UntrackView:;
    {
        LIST_ENTRY* it;
        ExAcquireFastMutex(&gViewLock);
        it = gViews.Flink;
        while (it != &gViews) {
            LIST_ENTRY* next = it->Flink;
            ARCTIC_VIEW* old = CONTAINING_RECORD(it, ARCTIC_VIEW, Link);
            if (old->ProcessId == processId) {
                RemoveEntryList(it);
                ExFreePoolWithTag(old, ARCTIC_TAG);
            }
            it = next;
        }
        ExReleaseFastMutex(&gViewLock);
    }

    view = ExAllocatePoolWithTag(NonPagedPool, sizeof(*view), ARCTIC_TAG);
    if (!view)
        return;

    view->ProcessId = processId;
    view->Base = base;
    view->Peb = LookupPebOf(processId);
    view->FnStop = fnStop;
    view->FnWaitIdle = fnWaitIdle;
    view->FnDetach = fnDetach;

    ExAcquireFastMutex(&gViewLock);
    InsertTailList(&gViews, &view->Link);
    ExReleaseFastMutex(&gViewLock);
}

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

static BOOLEAN LookupView(ULONG processId, ULONG64 base, ARCTIC_VIEW* out) {
    BOOLEAN found = FALSE;
    LIST_ENTRY* it;

    if (!out)
        return FALSE;
    RtlZeroMemory(out, sizeof(*out));

    ExAcquireFastMutex(&gViewLock);
    for (it = gViews.Flink; it != &gViews; it = it->Flink) {
        ARCTIC_VIEW* view = CONTAINING_RECORD(it, ARCTIC_VIEW, Link);
        if (view->ProcessId != processId)
            continue;
        if (base && view->Base != base)
            continue;
        *out = *view;
        found = TRUE;
        break;
    }
    ExReleaseFastMutex(&gViewLock);
    return found;
}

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
// recycled pid resolves to a different PEB and a dead pid to nothing, so a stale
// entry is dropped here rather than blocking the new map.
static BOOLEAN HasLiveView(ULONG processId) {
    BOOLEAN found = FALSE;
    PVOID peb = LookupPebOf(processId);
    LIST_ENTRY* it;

    ExAcquireFastMutex(&gViewLock);
    it = gViews.Flink;
    while (it != &gViews) {
        LIST_ENTRY* next = it->Flink;
        ARCTIC_VIEW* view = CONTAINING_RECORD(it, ARCTIC_VIEW, Link);
        if (view->ProcessId == processId) {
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
// Caller must be attached.
static PVOID FindExport(PVOID image, const char* name) {
    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)image;
    const IMAGE_NT_HEADERS64* nt;
    const IMAGE_DATA_DIRECTORY* dir;
    const IMAGE_EXPORT_DIRECTORY* exports;
    ULONG size;

    if (!image || !name)
        return NULL;
    if (!dos->e_magic || dos->e_magic != IMAGE_DOS_SIGNATURE)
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
    if ((ULONGLONG)dir->VirtualAddress + dir->Size > size)
        return NULL;

    exports = (const IMAGE_EXPORT_DIRECTORY*)((const UCHAR*)image + dir->VirtualAddress);
    if (exports->AddressOfNames >= size || exports->AddressOfNameOrdinals >= size ||
        exports->AddressOfFunctions >= size)
        return NULL;

    for (ULONG i = 0; i < exports->NumberOfNames; ++i) {
        const ULONG* names = (const ULONG*)((const UCHAR*)image + exports->AddressOfNames);
        const USHORT* ords = (const USHORT*)((const UCHAR*)image + exports->AddressOfNameOrdinals);
        const ULONG* funcs = (const ULONG*)((const UCHAR*)image + exports->AddressOfFunctions);

        if (names[i] >= size)
            continue;
        if (!NameAtEquals((const UCHAR*)image, size, names[i], name))
            continue;
        if (ords[i] >= exports->NumberOfFunctions)
            return NULL;
        if (funcs[ords[i]] >= size)
            return NULL;
        return (UCHAR*)image + funcs[ords[i]];
    }
    return NULL;
}

// Called from paths where nothing above has a handler.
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

// Caller must be attached. Walks PEB->Ldr->InLoadOrderModuleList.
// LDR_DATA_TABLE_ENTRY: 0x00 InLoadOrderLinks, 0x30 DllBase, 0x58 BaseDllName.
static PVOID FindModuleByBaseDllName(PVOID peb, const char* name) {
    PVOID ldr = NULL;
    LIST_ENTRY head;
    PVOID next;
    ULONG guard = 0;

    if (!peb || !name)
        return NULL;
    if (!SafePtr((PUCHAR)peb + 0x18, &ldr) || !ldr)
        return NULL;
    if (!SafeRead(&head, (PUCHAR)ldr + 0x10, sizeof(head)))
        return NULL;

    next = head.Flink;
    while (next && next != &head && guard++ < 4096) {
        UNICODE_STRING baseName;
        LIST_ENTRY links;
        PVOID dllBase = NULL;

        if (!SafeRead(&links, next, sizeof(links)))
            break;
        if (!SafePtr((PUCHAR)next + 0x30, &dllBase))
            break;
        if (!SafeRead(&baseName, (PUCHAR)next + 0x58, sizeof(baseName)))
            break;

        if (dllBase && baseName.Buffer && baseName.Length) {
            const ULONG cch = baseName.Length / sizeof(WCHAR);
            WCHAR want[64];
            WCHAR got[64];
            ULONG n = 0, k = 0;
            BOOLEAN same = TRUE;

            while (name[k] && k + 1 < RTL_NUMBER_OF(want)) {
                want[k] = (WCHAR)(UCHAR)name[k];
                ++k;
            }
            want[k] = 0;

            if (k == cch && cch <= RTL_NUMBER_OF(got) && SafeRead(got, baseName.Buffer, cch * sizeof(WCHAR))) {
                for (n = 0; n < cch; ++n) {
                    if (UpperW(want[n]) != UpperW(got[n])) {
                        same = FALSE;
                        break;
                    }
                }
                if (same)
                    return dllBase;
            }
        }
        next = links.Flink;
    }
    return NULL;
}

// A base below 4 GB in an x64 target is almost certainly the low half of a pointer
// that went through a DWORD. Recover the high half from the module list.
static PVOID RepairTruncatedBase(PVOID peb, ULONG64 candidate) {
    PVOID ldr = NULL;
    LIST_ENTRY head;
    PVOID next;
    ULONG guard = 0;

    if (!peb || candidate >= 0x100000000ULL)
        return NULL;
    if (!SafePtr((PUCHAR)peb + 0x18, &ldr) || !ldr)
        return NULL;
    if (!SafeRead(&head, (PUCHAR)ldr + 0x10, sizeof(head)))
        return NULL;

    next = head.Flink;
    while (next && next != &head && guard++ < 4096) {
        LIST_ENTRY links;
        PVOID dllBase = NULL;

        if (!SafeRead(&links, next, sizeof(links)))
            break;
        if (SafePtr((PUCHAR)next + 0x30, &dllBase) && dllBase &&
            ((ULONG64)(ULONG_PTR)dllBase & 0xFFFFFFFFULL) == candidate && (ULONG64)(ULONG_PTR)dllBase > 0xFFFFFFFFULL)
            return dllBase;

        next = links.Flink;
    }
    return NULL;
}

static PVOID LookupForwarder(const ARCTIC_FWD_ENTRY* fwds, ULONG fwdCount, const char* name) {
    for (ULONG i = 0; i < fwdCount; ++i) {
        if (!fwds[i].Base)
            continue;
        if (AsciiEqualNoCase(fwds[i].Name, name))
            return (PVOID)(ULONG_PTR)fwds[i].Base;
    }
    return NULL;
}

// ---------------------------------------------------------------------------
static VOID WidenAscii(const char* src, WCHAR* dst, ULONG cchMax) {
    ULONG i = 0;
    if (!dst || !cchMax)
        return;
    for (; src && src[i] && i + 1 < cchMax; ++i)
        dst[i] = (WCHAR)(UCHAR)src[i];
    dst[i] = 0;
}

static VOID Report(PCUNICODE_STRING keyPath, ULONG step, NTSTATUS status);

// ---------------------------------------------------------------------------
// ZwReadVirtualMemory / ZwWriteVirtualMemory: exported by ntoskrnl.exe but with
// no stub in ntoskrnl.lib, so they cannot be linked statically. Resolved by name
// here, which keeps the handle-based semantics LoadInTarget was written against.
// MmCopyVirtualMemory is the fallback for a build where even the Zw exports are
// absent. Kernel-side buffers are address-space invariant, so the copy's other
// process being "current" is safe either way. All call sites run at PASSIVE_LEVEL.
typedef NTSTATUS(NTAPI* PFN_ZW_READ_VM)(HANDLE, PVOID, PVOID, SIZE_T, PSIZE_T);
typedef NTSTATUS(NTAPI* PFN_ZW_WRITE_VM)(HANDLE, PVOID, const VOID*, SIZE_T, PSIZE_T);
typedef NTSTATUS(NTAPI* PFN_MM_COPY_VM)(PEPROCESS, PVOID, PEPROCESS, PVOID, SIZE_T, KPROCESSOR_MODE, PSIZE_T);

static PFN_ZW_READ_VM g_pfnZwReadVm;
static PFN_ZW_WRITE_VM g_pfnZwWriteVm;
static PFN_MM_COPY_VM g_pfnMmCopyVm;
static BOOLEAN gVmResolved;

static VOID ResolveVmRoutines(VOID) {
    UNICODE_STRING name;

    if (gVmResolved)
        return;
    gVmResolved = TRUE;

    RtlInitUnicodeString(&name, L"ZwReadVirtualMemory");
    g_pfnZwReadVm = (PFN_ZW_READ_VM)MmGetSystemRoutineAddress(&name);
    RtlInitUnicodeString(&name, L"ZwWriteVirtualMemory");
    g_pfnZwWriteVm = (PFN_ZW_WRITE_VM)MmGetSystemRoutineAddress(&name);
    RtlInitUnicodeString(&name, L"MmCopyVirtualMemory");
    g_pfnMmCopyVm = (PFN_MM_COPY_VM)MmGetSystemRoutineAddress(&name);

    if (!g_pfnZwReadVm || !g_pfnZwWriteVm)
        DbgPrint("ArcticMapper: vm routines ZwRead=%p ZwWrite=%p MmCopy=%p\n", g_pfnZwReadVm, g_pfnZwWriteVm,
                 g_pfnMmCopyVm);
}

static NTSTATUS ReferenceProcessByHandle(HANDLE process, PEPROCESS* out) {
    return ObReferenceObjectByHandle(process, 0, *PsProcessType, KernelMode, (PVOID*)out, NULL);
}

static NTSTATUS ArcticWriteVm(HANDLE process, PVOID address, const VOID* buffer, SIZE_T size) {
    NTSTATUS status;
    PEPROCESS target = NULL;
    SIZE_T copied = 0;

    ResolveVmRoutines();
    if (g_pfnZwWriteVm)
        return g_pfnZwWriteVm(process, address, buffer, size, NULL);
    if (!g_pfnMmCopyVm)
        return STATUS_NOT_IMPLEMENTED;

    status = ReferenceProcessByHandle(process, &target);
    if (!NT_SUCCESS(status))
        return status;
    status = g_pfnMmCopyVm(PsGetCurrentProcess(), (PVOID)buffer, target, address, size, KernelMode, &copied);
    ObDereferenceObject(target);
    if (NT_SUCCESS(status) && copied != size)
        return STATUS_PARTIAL_COPY;
    return status;
}

static NTSTATUS ArcticReadVm(HANDLE process, PVOID address, PVOID buffer, SIZE_T size) {
    NTSTATUS status;
    PEPROCESS target = NULL;
    SIZE_T copied = 0;

    ResolveVmRoutines();
    if (g_pfnZwReadVm)
        return g_pfnZwReadVm(process, address, buffer, size, NULL);
    if (!g_pfnMmCopyVm)
        return STATUS_NOT_IMPLEMENTED;

    status = ReferenceProcessByHandle(process, &target);
    if (!NT_SUCCESS(status))
        return status;
    status = g_pfnMmCopyVm(target, address, PsGetCurrentProcess(), buffer, size, KernelMode, &copied);
    ObDereferenceObject(target);
    if (NT_SUCCESS(status) && copied != size)
        return STATUS_PARTIAL_COPY;
    return status;
}

/* Parameter page written into the target:
     0x000  stub code
     0x080  UNICODE_STRING   (Buffer -> 0x0A0, absolute)
     0x0A0  wide module name (up to 128 WCHAR)
     0x1A0  ULONG  flags
     0x1A8  PVOID  base      (written by the stub via LdrLoadDll)
     0x1B0  ULONG  done      (set to 1 by the stub on return) */
#define STUB_CODE 0x000
#define STUB_US 0x080
#define STUB_NAME 0x0A0
#define STUB_FLAGS 0x1A0
#define STUB_BASE 0x1A8
#define STUB_DONE 0x1B0
#define STUB_SIZE 0x1000

/* LdrLoadDll(Path, Flags, ModuleFileName, ModuleHandle) on a real user thread.
   Run from kernel, NtCurrentTeb() returns &KPCR instead of the TEB, so the loader
   would read KPCR+0x60 as a PEB and dereference it - a NULL-derived fault at a
   structure offset, i.e. PAGE_FAULT_IN_NONPAGED_AREA 0x50. A genuine user thread
   has a genuine TEB, which is why this is a thread and not an in-kernel call.

   The stub is assembled in 64 bytes so the page is written in small pieces and
   nothing large lands on the kernel stack. */
static NTSTATUS LoadInTarget(HANDLE process, PVOID peb, const char* name, PVOID* outBase) {
    NTSTATUS status;
    PVOID page = NULL;
    SIZE_T size = STUB_SIZE;
    PVOID ntdll;
    PVOID load;
    UCHAR code[64];
    ULONG n = 0;
    WCHAR wide[ARCTIC_EXPORT_NAME_MAX];
    ULONG wlen = 0;
    UNICODE_STRING us;
    ULONG flags = 0;
    ULONG done = 0;
    HANDLE thread = NULL;
    LARGE_INTEGER timeout;
    PVOID base = NULL;

    if (!outBase)
        return STATUS_INVALID_PARAMETER;
    *outBase = NULL;
    if (!peb || !name)
        return STATUS_INVALID_PARAMETER;

    ntdll = FindModuleByBaseDllName(peb, "ntdll.dll");
    if (!ntdll)
        return STATUS_DLL_NOT_FOUND;
    load = FindExportSafe(ntdll, "LdrLoadDll");
    if (!load)
        return STATUS_PROCEDURE_NOT_FOUND;

    status = ZwAllocateVirtualMemory(process, &page, 0, &size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!NT_SUCCESS(status))
        return status;

    RtlZeroMemory(code, sizeof(code));

    code[n++] = 0x4C;
    code[n++] = 0x8B;
    code[n++] = 0xD1; /* mov  r10, rcx          */
    code[n++] = 0x31;
    code[n++] = 0xC9; /* xor  ecx, ecx           */
    code[n++] = 0x49;
    code[n++] = 0x8D;
    code[n++] = 0x92; /* lea  rdx,[r10+FLAGS]    */
    *(ULONG*)(code + n) = STUB_FLAGS;
    n += 4;
    code[n++] = 0x4D;
    code[n++] = 0x8D;
    code[n++] = 0x82; /* lea  r8, [r10+US]       */
    *(ULONG*)(code + n) = STUB_US;
    n += 4;
    code[n++] = 0x4D;
    code[n++] = 0x8D;
    code[n++] = 0x8A; /* lea  r9, [r10+BASE]     */
    *(ULONG*)(code + n) = STUB_BASE;
    n += 4;
    code[n++] = 0x48;
    code[n++] = 0xB8; /* mov  rax, LdrLoadDll    */
    *(ULONG64*)(code + n) = (ULONG64)(ULONG_PTR)load;
    n += 8;
    code[n++] = 0xFF;
    code[n++] = 0xD0; /* call rax                */
    code[n++] = 0x41;
    code[n++] = 0xC6;
    code[n++] = 0x82; /* mov  byte[r10+DONE], 1  */
    *(ULONG*)(code + n) = STUB_DONE;
    n += 4;
    code[n++] = 0x01;
    code[n++] = 0x31;
    code[n++] = 0xC0; /* xor  eax, eax           */
    code[n++] = 0xC3; /* ret                     */

    while (name[wlen] && wlen + 1 < RTL_NUMBER_OF(wide)) {
        wide[wlen] = (WCHAR)(UCHAR)name[wlen];
        ++wlen;
    }
    wide[wlen] = 0;

    us.Length = (USHORT)(wlen * sizeof(WCHAR));
    us.MaximumLength = (USHORT)((wlen + 1) * sizeof(WCHAR));
    us.Buffer = (PWSTR)((ULONG_PTR)page + STUB_NAME);

    status = ArcticWriteVm(process, (PUCHAR)page + STUB_CODE, code, n);
    if (NT_SUCCESS(status))
        status = ArcticWriteVm(process, (PUCHAR)page + STUB_US, &us, sizeof(us));
    if (NT_SUCCESS(status))
        status = ArcticWriteVm(process, (PUCHAR)page + STUB_NAME, wide, (wlen + 1) * sizeof(WCHAR));
    if (NT_SUCCESS(status))
        status = ArcticWriteVm(process, (PUCHAR)page + STUB_FLAGS, &flags, sizeof(flags));
    if (NT_SUCCESS(status))
        status = ArcticWriteVm(process, (PUCHAR)page + STUB_DONE, &done, sizeof(done));
    if (!NT_SUCCESS(status)) {
        SIZE_T freeSize = 0;
        ZwFreeVirtualMemory(process, &page, &freeSize, MEM_RELEASE);
        return status;
    }

    status =
        RtlCreateUserThread(process, NULL, FALSE, 0, 0, 0, (PVOID)((ULONG_PTR)page + STUB_CODE), page, &thread, NULL);
    if (!NT_SUCCESS(status)) {
        SIZE_T freeSize = 0;
        ZwFreeVirtualMemory(process, &page, &freeSize, MEM_RELEASE);
        return status;
    }

    /* Five seconds: LdrLoadDll may have to fault the image in from disk. */
    timeout.QuadPart = -50000000LL;
    status = ZwWaitForSingleObject(thread, TRUE, &timeout);
    if (NT_SUCCESS(status)) {
        ArcticReadVm(process, (PUCHAR)page + STUB_DONE, &done, sizeof(done));
        if (done)
            ArcticReadVm(process, (PUCHAR)page + STUB_BASE, &base, sizeof(base));
    }
    ZwClose(thread);

    {
        SIZE_T freeSize = 0;
        ZwFreeVirtualMemory(process, &page, &freeSize, MEM_RELEASE);
    }

    if (!NT_SUCCESS(status))
        return status;
    if (!done || !base)
        return STATUS_DLL_NOT_FOUND;

    *outBase = base;
    return STATUS_SUCCESS;
}

// ---------------------------------------------------------------------------
static NTSTATUS ResolveInModule(HANDLE process, PVOID peb, PVOID module, ULONG imageSize, const char* name,
                                ULONG ordinal, BOOLEAN byOrdinal, ULONG depth, const ARCTIC_FWD_ENTRY* fwds,
                                ULONG fwdCount, PVOID* out) {
    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)module;
    const IMAGE_NT_HEADERS64* nt;
    const IMAGE_DATA_DIRECTORY* dir;
    const IMAGE_EXPORT_DIRECTORY* exports;
    ULONG rva = 0;

    if (!out)
        return STATUS_INVALID_PARAMETER;
    *out = NULL;
    if (depth > 8)
        return STATUS_TOO_MANY_LINKS;
    if (!module || !imageSize)
        return STATUS_INVALID_IMAGE_FORMAT;
    if (byOrdinal == FALSE && !name)
        return STATUS_INVALID_PARAMETER;

    Report(&gServiceKey, 30, (NTSTATUS)depth);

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
    if ((ULONGLONG)dir->VirtualAddress + dir->Size > imageSize)
        return STATUS_INVALID_IMAGE_FORMAT;
    Report(&gServiceKey, 32, 0);

    exports = (const IMAGE_EXPORT_DIRECTORY*)((const UCHAR*)module + dir->VirtualAddress);
    if (exports->AddressOfNames >= imageSize || exports->AddressOfNameOrdinals >= imageSize ||
        exports->AddressOfFunctions >= imageSize)
        return STATUS_INVALID_IMAGE_FORMAT;
    Report(&gServiceKey, 33, 0);

    if (byOrdinal) {
        const ULONG* funcs = (const ULONG*)((const UCHAR*)module + exports->AddressOfFunctions);
        if (ordinal < exports->Base)
            return STATUS_PROCEDURE_NOT_FOUND;
        if (ordinal - exports->Base >= exports->NumberOfFunctions)
            return STATUS_PROCEDURE_NOT_FOUND;
        rva = funcs[ordinal - exports->Base];
    } else {
        const ULONG* names = (const ULONG*)((const UCHAR*)module + exports->AddressOfNames);
        const USHORT* ords = (const USHORT*)((const UCHAR*)module + exports->AddressOfNameOrdinals);
        const ULONG* funcs = (const ULONG*)((const UCHAR*)module + exports->AddressOfFunctions);
        BOOLEAN found = FALSE;

        for (ULONG i = 0; i < exports->NumberOfNames; ++i) {
            if (names[i] >= imageSize)
                continue;
            if (!NameAtEquals((const UCHAR*)module, imageSize, names[i], name))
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

    Report(&gServiceKey, 34, (NTSTATUS)rva);

    if (!rva || rva >= imageSize)
        return STATUS_PROCEDURE_NOT_FOUND;

    if (rva >= dir->VirtualAddress && rva < dir->VirtualAddress + dir->Size) {
        /* Forwarder. The string lives inside the export directory, so bound the
           scan by the directory end rather than the image end. */
        const ULONG fwdEnd = dir->VirtualAddress + dir->Size;
        char dllName[128];
        char funcName[128];
        const char* forward = (const char*)module + rva;
        ULONG n = 0;
        ULONG k;
        PVOID next;
        BOOLEAN fwdOrdinal = FALSE;
        ULONG fwdValue = 0;

        Report(&gServiceKey, 40, 0);

        while (rva + n < fwdEnd && forward[n] && forward[n] != '.')
            ++n;
        if (rva + n >= fwdEnd || forward[n] != '.' || !n)
            return STATUS_INVALID_IMAGE_FORMAT;

        if (n >= RTL_NUMBER_OF(dllName) - 5)
            return STATUS_BUFFER_TOO_SMALL;
        for (k = 0; k < n; ++k)
            dllName[k] = forward[k];

        if (n < 4 || !AsciiEqualNoCase(dllName + n - 4, ".dll")) {
            dllName[n++] = '.';
            dllName[n++] = 'd';
            dllName[n++] = 'l';
            dllName[n++] = 'l';
        }
        dllName[n] = 0;

        k = n + 1; /* skip the '.' */
        if (rva + k < fwdEnd && forward[k] == '#') {
            const ULONG digits = rva + k + 1;
            fwdOrdinal = TRUE;
            n = digits;
            while (n < fwdEnd && forward[n] >= '0' && forward[n] <= '9') {
                fwdValue = fwdValue * 10 + (ULONG)(forward[n] - '0');
                ++n;
            }
        } else {
            n = 0;
            while (rva + k + n < fwdEnd && forward[k + n] && n + 1 < RTL_NUMBER_OF(funcName)) {
                funcName[n] = forward[k + n];
                ++n;
            }
            funcName[n] = 0;
        }

        if (fwdOrdinal) {
            WCHAR tmp[16];
            ULONG t = 1, v = fwdValue, d = 0;
            gFunc[0] = L'#';
            if (!v) {
                gFunc[t++] = L'0';
            } else {
                while (v && d < RTL_NUMBER_OF(tmp)) {
                    tmp[d++] = (WCHAR)(L'0' + (v % 10));
                    v /= 10;
                }
                while (d)
                    gFunc[t++] = tmp[--d];
            }
            gFunc[t] = 0;
        } else {
            WidenAscii(funcName, gFunc, RTL_NUMBER_OF(gFunc));
        }
        WidenAscii(dllName, gFwd, RTL_NUMBER_OF(gFwd));

        Report(&gServiceKey, 36, 0);

        next = LookupForwarder(fwds, fwdCount, dllName);
        gDbg[8] = (ULONG)(ULONG_PTR)next;
        if (!next)
            next = FindModuleByBaseDllName(peb, dllName);
        if (!next) {
            PVOID loaded = NULL;
            if (NT_SUCCESS(LoadInTarget(process, peb, dllName, &loaded)))
                next = loaded;
        }

        /* kernel32 forwards apiset functions straight back to the apiset it was
           resolved from, so a table hit there re-enters the same module forever.
           The real implementation lives in kernelbase. */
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

            return ResolveInModule(process, peb, next, nextSize, fwdOrdinal ? NULL : funcName, fwdValue, fwdOrdinal,
                                   depth + 1, fwds, fwdCount, out);
        }
    }

    gDbg[4] = 2;
    Report(&gServiceKey, 41, 0);

    *out = (UCHAR*)module + rva;
    Report(&gServiceKey, 42, 0);
    return STATUS_SUCCESS;
}

static const struct {
    const char* from;
    const char* to;
} gApisetRedirects[] = {
    {"ext-ms-win-gdi-desktop-l1-1-0.dll", "gdi32full.dll"},
    {"SHUNIMPL.dll", "shcore.dll"},
};

// Caller must be attached and the view must be writable.
static NTSTATUS ResolveImports(HANDLE process, PVOID image, ULONG imageSize, PVOID peb, const ULONG64* bases,
                               ULONG baseCount, const ARCTIC_FWD_ENTRY* fwds, ULONG fwdCount) {
    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)image;
    const IMAGE_NT_HEADERS64* nt;
    const IMAGE_DATA_DIRECTORY* dir;
    IMAGE_IMPORT_DESCRIPTOR* descriptor;
    ULONG index = 0;
    ULONG maxDesc;

    Report(&gServiceKey, 20, 0);

    if (!image || !imageSize)
        return STATUS_INVALID_IMAGE_FORMAT;
    if (!peb)
        return STATUS_INVALID_PARAMETER; /* every fallback needs the PEB */

    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return STATUS_INVALID_IMAGE_FORMAT;
    if (dos->e_lfanew < 0 || dos->e_lfanew > 0x1000)
        return STATUS_INVALID_IMAGE_FORMAT;

    nt = (const IMAGE_NT_HEADERS64*)((const UCHAR*)image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return STATUS_INVALID_IMAGE_FORMAT;

    dir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir->VirtualAddress)
        return STATUS_SUCCESS;
    if ((ULONGLONG)dir->VirtualAddress + dir->Size > imageSize || !dir->Size)
        return STATUS_INVALID_IMAGE_FORMAT;

    descriptor = (IMAGE_IMPORT_DESCRIPTOR*)((UCHAR*)image + dir->VirtualAddress);
    maxDesc = dir->Size / sizeof(IMAGE_IMPORT_DESCRIPTOR);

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
            if (AsciiEqualNoCase(moduleName, gApisetRedirects[r].from)) {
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
            PVOID loaded = NULL;
            if (NT_SUCCESS(LoadInTarget(process, peb, moduleName, &loaded))) {
                module = loaded;
                source = 3;
            }
        }
        if (!module)
            return STATUS_PROCEDURE_NOT_FOUND;

        gSrc = source;
        gMod = (ULONG_PTR)module;
        Report(&gServiceKey, 22, (NTSTATUS)(ULONG_PTR)module);

        md = (const IMAGE_DOS_HEADER*)module;
        if (md->e_magic != IMAGE_DOS_SIGNATURE)
            return STATUS_INVALID_IMAGE_FORMAT;
        if (md->e_lfanew < 0 || md->e_lfanew > 0x1000)
            return STATUS_INVALID_IMAGE_FORMAT;
        mn = (const IMAGE_NT_HEADERS64*)((const UCHAR*)module + md->e_lfanew);
        if (mn->Signature != IMAGE_NT_SIGNATURE)
            return STATUS_INVALID_IMAGE_FORMAT;
        moduleSize = mn->OptionalHeader.SizeOfImage;
        if (!moduleSize)
            return STATUS_INVALID_IMAGE_FORMAT;

        /* OriginalFirstThunk may be absent in bound or hand-built images; fall
           back to FirstThunk, which still holds the names until we overwrite it. */
        nameRva = descriptor->OriginalFirstThunk ? descriptor->OriginalFirstThunk : descriptor->FirstThunk;
        if (nameRva >= imageSize || descriptor->FirstThunk >= imageSize)
            return STATUS_INVALID_IMAGE_FORMAT;

        names = (const ULONG64*)((UCHAR*)image + nameRva);
        thunks = (ULONG64*)((UCHAR*)image + descriptor->FirstThunk);

        {
            const ULONG_PTR end = (ULONG_PTR)image + imageSize;

            for (;; ++names, ++thunks) {
                PVOID function = NULL;
                NTSTATUS status;

                if ((ULONG_PTR)names + sizeof(*names) > end)
                    return STATUS_INVALID_IMAGE_FORMAT;
                if (!*names)
                    break;
                if ((ULONG_PTR)thunks + sizeof(*thunks) > end)
                    return STATUS_INVALID_IMAGE_FORMAT;

                if (*names & IMAGE_ORDINAL_FLAG64) {
                    status = ResolveInModule(process, peb, module, moduleSize, NULL, (ULONG)(*names & 0xFFFF), TRUE, 0,
                                             fwds, fwdCount, &function);
                } else {
                    const ULONG nameOffset = (ULONG)*names;
                    char exportName[ARCTIC_EXPORT_NAME_MAX];

                    if (nameOffset + sizeof(WORD) >= imageSize)
                        return STATUS_INVALID_IMAGE_FORMAT;
                    if (!CopyNameAt((const UCHAR*)image, imageSize, nameOffset + sizeof(WORD), exportName,
                                    RTL_NUMBER_OF(exportName)))
                        return STATUS_INVALID_IMAGE_FORMAT;

                    status = ResolveInModule(process, peb, module, moduleSize, exportName, 0, FALSE, 0, fwds, fwdCount,
                                             &function);
                }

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
// Runs a function in the target and waits for it to return.
static NTSTATUS CallFunction(HANDLE process, PVOID function, PVOID parameter, ULONG timeoutMs) {
    NTSTATUS status;
    HANDLE thread = NULL;
    LARGE_INTEGER timeout;

    if (!function)
        return STATUS_PROCEDURE_NOT_FOUND;

    status = RtlCreateUserThread(process, NULL, FALSE, 0, 0, 0, function, parameter, &thread, NULL);
    if (!NT_SUCCESS(status))
        return status;

    timeout.QuadPart = -10000LL * timeoutMs;
    status = ZwWaitForSingleObject(thread, TRUE, &timeout);

    /* A thread that ran to completion still reports success from the wait, so the
       exit status is what distinguishes a clean return from a faulted one. */
    if (NT_SUCCESS(status)) {
        ARCTIC_THREAD_BASIC_INFORMATION info;
        ULONG got = 0;
        if (NT_SUCCESS(ZwQueryInformationThread(thread, ThreadBasicInformation, &info, sizeof(info), &got))) {
            const ULONG code = (ULONG)info.ExitStatus;
            status = (code >= 0xC0000000UL && code < 0xD0000000UL) ? info.ExitStatus : STATUS_SUCCESS;
        }
    }

    ZwClose(thread);
    return status;
}

// Resolves the shim exports for a view we have no cache for. Caller must not be
// attached.
static VOID ResolveShimExports(HANDLE process, PVOID base, PVOID* fnStop, PVOID* fnWaitIdle, PVOID* fnDetach) {
    PEPROCESS target = NULL;
    KAPC_STATE apc;

    *fnStop = NULL;
    *fnWaitIdle = NULL;
    *fnDetach = NULL;

    if (!NT_SUCCESS(AttachToProcess(process, &target, &apc)))
        return;
    __try {
        *fnStop = FindExportSafe(base, "ArcticStop");
        *fnWaitIdle = FindExportSafe(base, "ArcticWaitIdle");
        *fnDetach = FindExportSafe(base, "ArcticDetach");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    DetachFromProcess(target, &apc);
}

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
    const IMAGE_DOS_HEADER* dos;
    const IMAGE_NT_HEADERS64* nt;
    PVOID fnInit = NULL, fnStop = NULL, fnWaitIdle = NULL, fnDetach = NULL;

    if (!processId || !pathBytes || !response)
        return STATUS_INVALID_PARAMETER;

    clientId.UniqueProcess = (HANDLE)(ULONG_PTR)processId;
    clientId.UniqueThread = NULL;
    InitializeObjectAttributes(&attributes, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);

    status = ZwOpenProcess(&process, ARCTIC_PROCESS_RIGHTS, &attributes, &clientId);
    if (!NT_SUCCESS(status))
        return status;
    Report(&gServiceKey, 10, status);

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

    /* FILE_EXECUTE is what makes SEC_IMAGE acceptable. The file stays read-only;
       the view is made writable by the map call, not by this open. */
    status = ZwCreateFile(&file, FILE_READ_DATA | FILE_EXECUTE | SYNCHRONIZE, &attributes, &ioStatus, NULL,
                          FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, FILE_OPEN,
                          FILE_NON_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0);
    if (!NT_SUCCESS(status))
        goto done;
    Report(&gServiceKey, 12, status);

    /* PAGE_EXECUTE_READWRITE here, not PAGE_READONLY: an image section caps the
       view at the section's own protection, so a read-only section yields a
       read-only view and the first IAT write faults. */
    status = ZwCreateSection(&section, SECTION_ALL_ACCESS, NULL, NULL, PAGE_EXECUTE_READWRITE, SEC_IMAGE, file);
    if (!NT_SUCCESS(status))
        goto done;
    Report(&gServiceKey, 13, status);

    status = ZwMapViewOfSection(section, process, &base, 0, 0, NULL, &viewSize, ViewUnmap, 0, PAGE_EXECUTE_READWRITE);
    if (!NT_SUCCESS(status))
        goto done;
    Report(&gServiceKey, 14, status);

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

    memset(&gDbg[0], 0, sizeof(gDbg));

    status = AttachToProcess(process, &target, &apc);
    if (!NT_SUCCESS(status)) {
        ZwUnmapViewOfSection(process, base);
        goto done;
    }
    Report(&gServiceKey, 15, 0);

    /* Everything below touches target memory through raw pointers. None of it has
       a handler above it, so a single bad read here is a 0x3B bugcheck rather than
       a failed IOCTL. */
    __try {
        dos = (const IMAGE_DOS_HEADER*)base;
        if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 || dos->e_lfanew > 0x1000) {
            status = STATUS_INVALID_IMAGE_FORMAT;
        } else {
            nt = (const IMAGE_NT_HEADERS64*)((const UCHAR*)base + dos->e_lfanew);
            if (nt->Signature != IMAGE_NT_SIGNATURE) {
                status = STATUS_INVALID_IMAGE_FORMAT;
            } else {
                imageSize = nt->OptionalHeader.SizeOfImage;
                Report(&gServiceKey, 23, imageSize);

                /* Cache the shim exports BEFORE the entry point runs: the entry
                   erases the headers, which removes the export directory from the
                   target and makes these unresolvable later. */
                fnInit = FindExportSafe(base, "ArcticInit");
                fnStop = FindExportSafe(base, "ArcticStop");
                fnWaitIdle = FindExportSafe(base, "ArcticWaitIdle");
                fnDetach = FindExportSafe(base, "ArcticDetach");
                gDbg[8] = (ULONG)(ULONG_PTR)fnInit;

                status = ResolveImports(process, base, imageSize, GetPeb(target), bases, baseCount, fwds, fwdCount);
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

    /* Nothing ran the entry point, so DllMain never ran. ArcticInit is the
       replacement and does everything DllMain would have. Only an absent export is
       tolerated, for an image that needs no init at all. */
    __try {
        status = CallFunction(process, fnInit, base, 20000);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        status = GetExceptionCode();
        if (NT_SUCCESS(status))
            status = STATUS_UNSUCCESSFUL;
    }
    Report(&gServiceKey, 17, status);
    if (status == STATUS_PROCEDURE_NOT_FOUND)
        status = STATUS_SUCCESS;

    if (!NT_SUCCESS(status)) {
        if (status == STATUS_TIMEOUT) {
            /* A timeout leaves the worker inside the image. Hand the base back and
               track it, or teardown can never find the view and the next map
               installs a second hook set over this one. */
            response->Base = (ULONG64)base;
            response->MappedSize = (ULONG)viewSize;
            TrackViewFull(processId, (ULONG64)base, (ULONG64)(ULONG_PTR)fnStop, (ULONG64)(ULONG_PTR)fnWaitIdle,
                          (ULONG64)(ULONG_PTR)fnDetach);
        } else {
            __try {
                ZwUnmapViewOfSection(process, base);
            } __except (EXCEPTION_EXECUTE_HANDLER) {
            }
        }
        goto done;
    }

    Report(&gServiceKey, 18, 0);
    response->Base = (ULONG64)base;
    response->MappedSize = (ULONG)viewSize;
    TrackViewFull(processId, (ULONG64)base, (ULONG64)(ULONG_PTR)fnStop, (ULONG64)(ULONG_PTR)fnWaitIdle,
                  (ULONG64)(ULONG_PTR)fnDetach);

done:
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
static NTSTATUS UnmapDll(ULONG processId, ULONG64 base) {
    NTSTATUS status;
    HANDLE process = NULL;
    OBJECT_ATTRIBUTES attributes;
    CLIENT_ID clientId;
    NTSTATUS stopStatus = 0;
    ARCTIC_VIEW cached;
    PVOID fnStop = NULL, fnWaitIdle = NULL, fnDetach = NULL;

    if (!processId || !base)
        return STATUS_INVALID_PARAMETER;

    clientId.UniqueProcess = (HANDLE)(ULONG_PTR)processId;
    clientId.UniqueThread = NULL;
    InitializeObjectAttributes(&attributes, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);

    status = ZwOpenProcess(&process, ARCTIC_PROCESS_RIGHTS, &attributes, &clientId);
    if (!NT_SUCCESS(status))
        return status;
    Report(&gServiceKey, 50, status);

    /* Cached addresses first: the shim erases its headers, so a name lookup after
       the entry point ran cannot work. */
    if (LookupView(processId, base, &cached)) {
        fnStop = (PVOID)(ULONG_PTR)cached.FnStop;
        fnWaitIdle = (PVOID)(ULONG_PTR)cached.FnWaitIdle;
        fnDetach = (PVOID)(ULONG_PTR)cached.FnDetach;
    }
    if (!fnStop || !fnWaitIdle || !fnDetach)
        ResolveShimExports(process, (PVOID)(ULONG_PTR)base, &fnStop, &fnWaitIdle, &fnDetach);

    __try {
        if (!fnStop && !fnWaitIdle && !fnDetach) {
            /* Nothing to call: the image has no shim exports at all. Assume it is
               safe to release. */
            status = STATUS_SUCCESS;
        } else {
            status = CallFunction(process, fnStop, (PVOID)(ULONG_PTR)base, 5000);
            stopStatus = status;
            if (status == STATUS_PROCEDURE_NOT_FOUND)
                status = STATUS_SUCCESS;
            Report(&gServiceKey, 51, status);

            if (NT_SUCCESS(status)) {
                status = CallFunction(process, fnWaitIdle, (PVOID)(ULONG_PTR)base, 30000);
                if (status == STATUS_PROCEDURE_NOT_FOUND)
                    status = STATUS_SUCCESS;
                Report(&gServiceKey, 52, status);
            }
            if (NT_SUCCESS(status)) {
                status = CallFunction(process, fnDetach, (PVOID)(ULONG_PTR)base, 15000);
                if (status == STATUS_PROCEDURE_NOT_FOUND)
                    status = STATUS_SUCCESS;
                Report(&gServiceKey, 53, status);
            }
            if (NT_SUCCESS(status)) {
                LARGE_INTEGER delay;
                delay.QuadPart = -2000 * 10000LL;
                KeDelayExecutionThread(KernelMode, FALSE, &delay);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        status = GetExceptionCode();
        if (NT_SUCCESS(status))
            status = STATUS_UNSUCCESSFUL;
        Report(&gServiceKey, 55, status);
    }

    Report(&gServiceKey, 60, stopStatus);

    if (NT_SUCCESS(status)) {
        status = ZwUnmapViewOfSection(process, (PVOID)(ULONG_PTR)base);
        Report(&gServiceKey, 54, status);
    }

    ZwClose(process);
    return status;
}

// ---------------------------------------------------------------------------
// Shared by DriverUnload and IOCTL_ARCTIC_UNLOAD. Idempotent.
static VOID ArcticTeardown(VOID) {
    UNICODE_STRING name;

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

    /* Device first, then the file object: the object must still be valid when it
       is marked for deletion, and the file object is the reference keeping it
       alive. */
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

    KeWaitForMutexObject(&gIoctlLock, Executive, KernelMode, FALSE, NULL);
    __try {
        switch (stack->Parameters.DeviceIoControl.IoControlCode) {
        case IOCTL_ARCTIC_MAP: {
            PARCTIC_MAP_REQUEST request;
            ARCTIC_MAP_RESPONSE response;
            ULONG baseCount, fwdCount, header, basesBytes, fwdsBytes, available, chars;
            const WCHAR* pathSrc;

            if (!input || inputLength < sizeof(ARCTIC_MAP_REQUEST) || inputLength < sizeof(ARCTIC_MAP_RESPONSE)) {
                status = STATUS_BUFFER_TOO_SMALL;
                break;
            }
            if (outputLength < sizeof(ARCTIC_MAP_RESPONSE)) {
                status = STATUS_BUFFER_TOO_SMALL;
                break;
            }

            request = (PARCTIC_MAP_REQUEST)input;
            RtlZeroMemory(&response, sizeof(response));

            baseCount = request->BaseCount > ARCTIC_MAX_BASES ? ARCTIC_MAX_BASES : request->BaseCount;
            fwdCount = request->FwdCount > ARCTIC_MAX_FWD ? ARCTIC_MAX_FWD : request->FwdCount;

            header = sizeof(ARCTIC_MAP_REQUEST);
            basesBytes = baseCount * sizeof(ULONG64);
            fwdsBytes = fwdCount * sizeof(ARCTIC_FWD_ENTRY);
            if (inputLength < header + basesBytes + fwdsBytes) {
                status = STATUS_BUFFER_TOO_SMALL;
                break;
            }

            available = (inputLength - header - basesBytes - fwdsBytes) / sizeof(WCHAR);
            chars = request->PathChars / sizeof(WCHAR);
            if (chars > ARCTIC_MAX_PATH_CHARS)
                chars = ARCTIC_MAX_PATH_CHARS;
            if (chars > available)
                chars = available;
            if (!chars) {
                status = STATUS_BUFFER_TOO_SMALL;
                break;
            }

            pathSrc = (const WCHAR*)((const UCHAR*)input + header + basesBytes + fwdsBytes);
            RtlCopyMemory(gPath, pathSrc, chars * sizeof(WCHAR));
            gPath[chars] = 0;

            if (HasLiveView(request->ProcessId)) {
                /* Severity 3, so the IRP fails. The response still has to be
                   written, or the client sees a zeroed Status. */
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

            RtlCopyMemory(input, &response, sizeof(response));
            status = response.Status;
            information = sizeof(response);
            break;
        }

        case IOCTL_ARCTIC_UNMAP: {
            ARCTIC_MAP_RESPONSE response;
            PARCTIC_UNMAP_REQUEST request;

            if (!input || inputLength < sizeof(ARCTIC_UNMAP_REQUEST) || outputLength < sizeof(ARCTIC_MAP_RESPONSE)) {
                status = STATUS_BUFFER_TOO_SMALL;
                break;
            }

            request = (PARCTIC_UNMAP_REQUEST)input;
            RtlZeroMemory(&response, sizeof(response));

            status = UnmapDll(request->ProcessId, request->Base);
            response.Status = status;
            if (NT_SUCCESS(status))
                UntrackView(request->ProcessId);

            /* Without this the client cannot tell success from failure:
               Information would be 0 and the buffer untouched. */
            RtlCopyMemory(input, &response, sizeof(response));
            information = sizeof(response);
            break;
        }

        case IOCTL_ARCTIC_UNLOAD: {
            ARCTIC_MAP_RESPONSE response;

            if (!input || outputLength < sizeof(response)) {
                status = STATUS_BUFFER_TOO_SMALL;
                break;
            }
            RtlZeroMemory(&response, sizeof(response));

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
    OBJECT_ATTRIBUTES attributes;
    UNICODE_STRING valueName;
    ULONG_PTR pointer = gDriverPtr;

    if (KeGetCurrentIrql() != PASSIVE_LEVEL)
        return;
    if (!keyPath || !keyPath->Buffer)
        return;

    if (!gReportKey && !gReportTried) {
        ULONG disposition = 0;
        NTSTATUS keyStatus;

        gReportTried = TRUE;
        InitializeObjectAttributes(&attributes, (PUNICODE_STRING)keyPath, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE,
                                   NULL, NULL);
        keyStatus =
            ZwCreateKey(&gReportKey, KEY_SET_VALUE, &attributes, 0, NULL, REG_OPTION_NON_VOLATILE, &disposition);
        if (!NT_SUCCESS(keyStatus)) {
            UNICODE_STRING fallback;
            RtlInitUnicodeString(&fallback, ARCTIC_FALLBACK_KEY_NAME);
            InitializeObjectAttributes(&attributes, &fallback, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
            keyStatus =
                ZwCreateKey(&gReportKey, KEY_SET_VALUE, &attributes, 0, NULL, REG_OPTION_VOLATILE, &disposition);
        }
        if (!NT_SUCCESS(keyStatus))
            gReportKey = NULL;
    }

    key = gReportKey;
    if (!key)
        return;

    /* Always: enough to identify the step that was running when a fault hit. */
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

    if (!gVerbose)
        return;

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

    for (ULONG i = 0; i < RTL_NUMBER_OF(gDbg); ++i) {
        WCHAR name[8];
        name[0] = L'D';
        name[1] = i >= 10 ? (WCHAR)(L'0' + (i / 10)) : 0;
        name[2] = (WCHAR)(L'0' + (i % 10));
        name[3] = 0;
        RtlInitUnicodeString(&valueName, name);
        ZwSetValueKey(key, &valueName, 0, REG_DWORD, &gDbg[i], sizeof(ULONG));
    }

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

    /* Keeps the relocation anchor referenced and therefore in the image. */
    g_RelocAnchor[0] = (PVOID)ArcticRelocAnchor;

    InitializeListHead(&gViews);
    ExInitializeFastMutex(&gViewLock);
    KeInitializeMutex(&gIoctlLock, 0);

    /* Resolve the by-name virtual-memory routines once, at PASSIVE_LEVEL, before
       any IOCTL can reach them. */
    ResolveVmRoutines();

    gDriverPtr = (ULONG_PTR)driver;
    gName[0] = 0;
    gFwd[0] = 0;
    gFunc[0] = 0;

    /* Set gVerbose = TRUE here while diagnosing; it costs a few dozen registry
       writes per map. */
    gVerbose = FALSE;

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
        PDEVICE_OBJECT existing = NULL;

        status = IoGetDeviceObjectPointer(&deviceName, FILE_ALL_ACCESS, &gDeviceFile, &existing);
        Report(&gServiceKey, 30, status);
        if (!NT_SUCCESS(status))
            return status;

        existing->DriverObject = driver;
        existing->Flags |= DO_BUFFERED_IO;
        existing->Flags &= ~DO_DEVICE_INITIALIZING;
        gDevice = existing;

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
