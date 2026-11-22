#!/usr/bin/env python3
# Applies the ArcticMapper hardening patches. Every anchor must match exactly
# once or nothing is written. Run the ast check below before running this.
import argparse, shutil, sys
from pathlib import Path

P = []
def p(name, old, new): P.append((name, old, new))

# --- globals
p("globals", "static PFN_PS_GET_PEB g_pfnGetPeb;",
  "static KMUTEX gIoctlLock;\nstatic HANDLE gReportKey;\n"
  "static BOOLEAN gReportTried;\n\nstatic PFN_PS_GET_PEB g_pfnGetPeb;")

# --- Report: PASSIVE assert, cached key
p("report irql", "    HANDLE key = NULL;\n",
  "    HANDLE key;\n\n    if (KeGetCurrentIrql() != PASSIVE_LEVEL) return;\n")
p("report cache",
  "    InitializeObjectAttributes(&attributes, (PUNICODE_STRING)keyPath,\n"
  "        OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);\n"
  "    if (!NT_SUCCESS(ZwOpenKey(&key, KEY_SET_VALUE, &attributes))) return;\n",
  "    if (!gReportKey && !gReportTried)\n    {\n        gReportTried = TRUE;\n"
  "        InitializeObjectAttributes(&attributes, (PUNICODE_STRING)keyPath,\n"
  "            OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);\n"
  "        if (!NT_SUCCESS(ZwOpenKey(&gReportKey, KEY_SET_VALUE, &attributes)))\n"
  "            gReportKey = NULL;\n    }\n\n    key = gReportKey;\n    if (!key) return;\n")
p("report close", "        (ULONG)(wcslen(gName) + 1) * sizeof(WCHAR));\n\n    ZwClose(key);\n}",
  "        (ULONG)(wcslen(gName) + 1) * sizeof(WCHAR));\n}")

# --- FindExport: bound e_lfanew, add SEH wrapper
p("findexport bound", "    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return NULL;\n",
  "    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return NULL;\n"
  "    if (dos->e_lfanew < 0 || dos->e_lfanew > 0x1000) return NULL;\n")
p("findexport safe", "static WCHAR UpperW(WCHAR c)",
  "// Called from the unmap and unload paths, where nothing above has a handler.\n"
  "static PVOID FindExportSafe(PVOID image, const char* name)\n{\n    __try\n    {\n"
  "        return FindExport(image, name);\n    }\n"
  "    __except (EXCEPTION_EXECUTE_HANDLER)\n    {\n        return NULL;\n    }\n}\n\n"
  "static WCHAR UpperW(WCHAR c)")

# --- ResolveInModule
p("resolve bound",
  "    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return STATUS_INVALID_IMAGE_FORMAT;\n"
  "    nt = (const IMAGE_NT_HEADERS64*)((const UCHAR*)module + dos->e_lfanew);\n",
  "    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return STATUS_INVALID_IMAGE_FORMAT;\n"
  "    if (dos->e_lfanew < 0 || dos->e_lfanew > 0x1000) return STATUS_INVALID_IMAGE_FORMAT;\n"
  "    nt = (const IMAGE_NT_HEADERS64*)((const UCHAR*)module + dos->e_lfanew);\n")
p("fwd bound", "            if (nd->e_magic == IMAGE_DOS_SIGNATURE)\n            {\n",
  "            if (nd->e_magic == IMAGE_DOS_SIGNATURE &&\n"
  "                nd->e_lfanew >= 0 && nd->e_lfanew <= 0x1000)\n            {\n")
p("depth", "    if (depth > 32) return STATUS_TOO_MANY_LINKS;",
  "    if (depth > 8) return STATUS_TOO_MANY_LINKS;")
p("dllname static", "        CHAR dllName[128];", "        static CHAR dllName[128];")

# --- ResolveImports
p("desc bound",
  "    for (; descriptor->Name; ++descriptor, ++index)\n",
  "    // Without a terminator this walks off the view.\n"
  "    const ULONG maxDesc = dir->Size / sizeof(IMAGE_IMPORT_DESCRIPTOR);\n\n"
  "    for (; descriptor->Name && index < maxDesc; ++descriptor, ++index)\n")
p("apiset dedupe",
  "                moduleName = gApisetRedirects[r].to;\n                break;\n"
  "            }\n        }\n"
  "        for (ULONG r = 0; r < RTL_NUMBER_OF(gApisetRedirects); ++r)\n        {\n"
  "            if (_stricmp(moduleName, gApisetRedirects[r].from) == 0)\n            {\n"
  "                moduleName = gApisetRedirects[r].to;\n                break;\n"
  "            }\n        }\n",
  "                moduleName = gApisetRedirects[r].to;\n                break;\n"
  "            }\n        }\n")

# --- LoadInTarget
p("wide static", "    WCHAR wide[128];", "    static WCHAR wide[128];")
p("borrow reserve",
  "        PVOID borrowBase = PsGetThreadTeb(KeGetCurrentThread());\n"
  "        SIZE_T borrowSize = 0x1000;\n        ULONG borrowOld = 0;\n\n"
  "        if (!borrowBase) return NULL;\n\n        shadow.Address = borrowBase;\n"
  "        shadow.Active = FALSE;\n        copySize = 0x1000;\n"
  "        gDbg[10] = (ULONG)ZwProtectVirtualMemory(process, &borrowBase, &borrowSize,\n"
  "            PAGE_READWRITE, &borrowOld);\n",
  "        PVOID borrowBase = PsGetThreadTeb(KeGetCurrentThread());\n"
  "        PVOID at = borrowBase;\n        SIZE_T borrowSize = 0x2000;\n"
  "        ULONG borrowOld = 0;\n\n        if (!borrowBase) return NULL;\n\n"
  "        // The borrow address is ours and unmapped in the target, so protecting\n"
  "        // it first fails. Reserve, then protect.\n"
  "        gDbg[10] = (ULONG)ZwAllocateVirtualMemory(process, &at, 0, &borrowSize,\n"
  "            MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);\n"
  "        if (!NT_SUCCESS(gDbg[10]) || at != borrowBase) return NULL;\n\n"
  "        borrowSize = 0x2000;\n        borrowOld = 0;\n"
  "        if (!NT_SUCCESS(ZwProtectVirtualMemory(process, &at, &borrowSize,\n"
  "            PAGE_READWRITE, &borrowOld))) return NULL;\n\n"
  "        shadow.Address = borrowBase;\n        shadow.Active = TRUE;\n"
  "        copySize = 0x1000;\n")

# --- CallExport
p("callsafe", "    function = FindExport(image, name);",
  "    function = FindExportSafe(image, name);")

# --- MapDll: guard init, do not unmap under a live thread
p("init guard",
  "    status = CallExport(process, base, \"ArcticInit\", 20000);\n"
  "    Report(&gServiceKey, 17, status);\n"
  "    if (status == STATUS_PROCEDURE_NOT_FOUND)\n        status = STATUS_SUCCESS;\n\n"
  "    if (!NT_SUCCESS(status))\n    {\n        ZwUnmapViewOfSection(process, base);\n"
  "        goto done;\n    }\n",
  "    __try\n    {\n        status = CallExport(process, base, \"ArcticInit\", 20000);\n    }\n"
  "    __except (EXCEPTION_EXECUTE_HANDLER)\n    {\n        status = GetExceptionCode();\n"
  "        if (NT_SUCCESS(status)) status = STATUS_UNSUCCESSFUL;\n    }\n"
  "    Report(&gServiceKey, 17, status);\n"
  "    if (status == STATUS_PROCEDURE_NOT_FOUND)\n        status = STATUS_SUCCESS;\n\n"
  "    if (!NT_SUCCESS(status))\n    {\n"
  "        // A timeout leaves the worker inside the image; hand the base back.\n"
  "        if (status != STATUS_TIMEOUT)\n        {\n"
  "            __try { ZwUnmapViewOfSection(process, base); }\n"
  "            __except (EXCEPTION_EXECUTE_HANDLER) {}\n        }\n        else\n        {\n"
  "            response->Base = (ULONG64)base;\n"
  "            response->MappedSize = (ULONG)viewSize;\n        }\n        goto done;\n    }\n")

# --- UnmapDll: SEH, drop duplicate detach
p("unmap try",
  "    if (!NT_SUCCESS(status)) return status;\n\n"
  "    // Stop the worker and let it leave the image before the view goes. A missing\n",
  "    if (!NT_SUCCESS(status)) return status;\n\n"
  "    // Every step below walks user memory; the base may already be gone.\n"
  "    __try\n    {\n"
  "    // Stop the worker and let it leave the image before the view goes. A missing\n")
p("unmap dedupe",
  "    if (NT_SUCCESS(status))\n    {\n"
  "        status = CallExport(process, (PVOID)base, \"ArcticDetach\", 15000);\n"
  "        if (status == STATUS_PROCEDURE_NOT_FOUND)\n            status = STATUS_SUCCESS;\n"
  "    }\n\n    if (NT_SUCCESS(status))\n    {\n        LARGE_INTEGER delay;\n"
  "        delay.QuadPart = -2000 * 10000LL;\n"
  "        KeDelayExecutionThread(KernelMode, FALSE, &delay);\n    }\n\n"
  "    if (NT_SUCCESS(status))\n    {\n"
  "        status = CallExport(process, (PVOID)base, \"ArcticDetach\", 15000);\n"
  "        if (status == STATUS_PROCEDURE_NOT_FOUND)\n            status = STATUS_SUCCESS;\n"
  "    }\n\n    if (NT_SUCCESS(status))\n    {\n        LARGE_INTEGER delay;\n"
  "        delay.QuadPart = -2000 * 10000LL;\n"
  "        KeDelayExecutionThread(KernelMode, FALSE, &delay);\n    }\n",
  "    if (NT_SUCCESS(status))\n    {\n"
  "        status = CallExport(process, (PVOID)base, \"ArcticDetach\", 15000);\n"
  "        if (status == STATUS_PROCEDURE_NOT_FOUND)\n            status = STATUS_SUCCESS;\n"
  "    }\n\n    if (NT_SUCCESS(status))\n    {\n        LARGE_INTEGER delay;\n"
  "        delay.QuadPart = -2000 * 10000LL;\n"
  "        KeDelayExecutionThread(KernelMode, FALSE, &delay);\n    }\n")
p("unmap tail",
  "    if (!NT_SUCCESS(status))\n    {\n        ZwClose(process);\n        return status;\n    }\n\n"
  "    status = ZwUnmapViewOfSection(process, (PVOID)base);\n    ZwClose(process);\n"
  "    return status;\n}\n",
  "    }\n    __except (EXCEPTION_EXECUTE_HANDLER)\n    {\n"
  "        status = GetExceptionCode();\n"
  "        if (NT_SUCCESS(status)) status = STATUS_UNSUCCESSFUL;\n    }\n\n"
  "    if (NT_SUCCESS(status))\n        status = ZwUnmapViewOfSection(process, (PVOID)base);\n\n"
  "    ZwClose(process);\n    return status;\n}\n")

# --- DriverUnload
p("unload lock",
  "    while (!IsListEmpty(&gViews))\n    {\n        LIST_ENTRY* entry = RemoveHeadList(&gViews);\n"
  "        ARCTIC_VIEW* view = CONTAINING_RECORD(entry, ARCTIC_VIEW, Link);\n"
  "        UnmapDll(view->ProcessId, view->Base);\n"
  "        ExFreePoolWithTag(view, ARCTIC_TAG);\n    }\n",
  "    // Popped under the lock, unmapped outside it: UnmapDll blocks for seconds.\n"
  "    for (;;)\n    {\n        ARCTIC_VIEW* view;\n\n        ExAcquireFastMutex(&gViewLock);\n"
  "        if (IsListEmpty(&gViews))\n        {\n"
  "            ExReleaseFastMutex(&gViewLock);\n            break;\n        }\n"
  "        view = CONTAINING_RECORD(RemoveHeadList(&gViews), ARCTIC_VIEW, Link);\n"
  "        ExReleaseFastMutex(&gViewLock);\n\n"
  "        __try { UnmapDll(view->ProcessId, view->Base); }\n"
  "        __except (EXCEPTION_EXECUTE_HANDLER) {}\n"
  "        ExFreePoolWithTag(view, ARCTIC_TAG);\n    }\n")
p("unload key close", "    // Last, in case anything above beacons.\n",
  "    if (gReportKey)\n    {\n        ZwClose(gReportKey);\n        gReportKey = NULL;\n    }\n\n"
  "    // Last, in case anything above beacons.\n")

# --- DispatchDeviceControl
p("dispatch lock",
  "    Report(&gServiceKey, 7, (NTSTATUS)inputLength);\n\n"
  "    switch (stack->Parameters.DeviceIoControl.IoControlCode)\n    {\n",
  "    Report(&gServiceKey, 7, (NTSTATUS)inputLength);\n\n"
  "    // gPath, gName, gFwd, gFunc and gDbg are single-copy.\n"
  "    KeWaitForMutexObject(&gIoctlLock, Executive, KernelMode, FALSE, NULL);\n"
  "    __try\n    {\n"
  "    switch (stack->Parameters.DeviceIoControl.IoControlCode)\n    {\n")
p("dispatch except", "    default:\n        break;\n    }\n\n    irp->IoStatus.Status = status;\n",
  "    default:\n        break;\n    }\n    }\n"
  "    __except (EXCEPTION_EXECUTE_HANDLER)\n    {\n"
  "        status = GetExceptionCode();\n"
  "        if (NT_SUCCESS(status)) status = STATUS_UNSUCCESSFUL;\n"
  "        information = 0;\n    }\n    KeReleaseMutex(&gIoctlLock, FALSE);\n\n"
  "    irp->IoStatus.Status = status;\n")

# --- DriverEntry
p("entry mutex", "    ExInitializeFastMutex(&gViewLock);\n",
  "    ExInitializeFastMutex(&gViewLock);\n    KeInitializeMutex(&gIoctlLock, 0);\n")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("source", type=Path)
    ap.add_argument("--dry-run", action="store_true")
    a = ap.parse_args()

    raw = a.source.read_bytes().decode("utf-8", "surrogateescape")
    crlf = "\r\n" in raw
    src = raw.replace("\r\n", "\n")

    if "FindExportSafe" in src:
        sys.exit("already patched")

    text, bad = src, []
    for name, old, new in P:
        n = text.count(old)
        if n != 1:
            bad.append(f"{name}: matched {n}x")
            continue
        text = text.replace(old, new, 1)

    if bad:
        sys.exit("FAILED, nothing written:\n  " + "\n  ".join(bad))

    print(f"{len(P)} patches matched.")
    if a.dry_run:
        print("dry run, not written")
        return

    shutil.copy2(a.source, a.source.with_suffix(a.source.suffix + ".bak"))
    a.source.write_bytes(text.replace("\n", "\r\n" if crlf else "\n")
                         .encode("utf-8", "surrogateescape"))
    print(f"written, backup at {a.source.name}.bak")


if __name__ == "__main__":
    main()