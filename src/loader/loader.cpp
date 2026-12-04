#define _CRT_SECURE_NO_WARNINGS
// loader.cpp - user-mode client for ArcticMapper.sys
#include <windows.h>
#include <winioctl.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <vector>
#include "..\driver\ArcticMapper.h"
#pragma comment(lib, "advapi32.lib")

// ---------------------------------------------------------------------------
// Session file: map writes pid+base here, --unmap reads it back. Shipping
// users should never have to copy hex out of a console.
// ---------------------------------------------------------------------------
static void SessionPath(wchar_t* out, size_t cch) {
    const char* local = getenv("LOCALAPPDATA");
    wchar_t wlocal[MAX_PATH] = L"";
    if (local)
        MultiByteToWideChar(CP_ACP, 0, local, -1, wlocal, MAX_PATH);
    swprintf_s(out, cch, L"%s\\ArcticCS2\\session.txt", wlocal[0] ? wlocal : L".");
}

static void SaveSession(DWORD pid, ULONG64 base, const wchar_t* dll) {
    wchar_t path[MAX_PATH];
    SessionPath(path, MAX_PATH);
    wchar_t dir[MAX_PATH];
    wcscpy_s(dir, path);
    wchar_t* slash = wcsrchr(dir, L'\\');
    if (slash) {
        *slash = 0;
        CreateDirectoryW(dir, NULL);
    }
    FILE* f = _wfopen(path, L"w");
    if (!f)
        return;
    fwprintf(f, L"%lu %llx %s\n", pid, (unsigned long long)base, dll);
    fclose(f);
}

static bool LoadSession(DWORD& pid, ULONG64& base) {
    wchar_t path[MAX_PATH];
    SessionPath(path, MAX_PATH);
    FILE* f = _wfopen(path, L"r");
    if (!f)
        return false;
    wchar_t dll[MAX_PATH] = L"";
    const int n = fwscanf_s(f, L"%lu %llx %lws", &pid, &base, dll, (unsigned)(sizeof(dll) / sizeof(wchar_t)));
    fclose(f);
    return n >= 2 && pid != 0 && base != 0;
}

static bool IsUserAdmin() {
    HANDLE token = NULL;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return false;
    TOKEN_ELEVATION elev = {0};
    DWORD len = 0;
    const BOOL ok = GetTokenInformation(token, TokenElevation, &elev, sizeof(elev), &len);
    CloseHandle(token);
    return ok && elev.TokenIsElevated != 0;
}

static DWORD FindPid(const wchar_t* arg) {
    DWORD pid = (DWORD)_wtoi(arg);
    if (pid)
        return pid;

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return 0;

    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    DWORD found = 0;

    if (Process32FirstW(snap, &pe)) {
        do {
            if (!_wcsicmp(pe.szExeFile, arg)) {
                found = pe.th32ProcessID;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

static HANDLE OpenDevice() {
    return CreateFileW(L"\\\\.\\ArcticMapper", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                       OPEN_EXISTING, 0, NULL);
}

// Runs LoadLibraryA on a real thread inside the target and returns the base it
// produced. The kernel never runs the loader itself, so a missing import module -
// or an apiset name, which resolves to its host and never enters the module list -
// has to be brought in from out here. The base is what the driver needs, because
// an apiset name cannot be looked up by name afterwards.
//
// kernel32's base is identical in every process for a given boot (system DLLs
// randomize per-boot, not per-process), so the local GetProcAddress result is
// valid in the target. Same assumption every CreateRemoteThread injector makes.
static HMODULE RemoteLoadLibrary(HANDLE proc, const char* name) {
    typedef HMODULE(WINAPI * PFN_LOADLIBRARYA)(LPCSTR);

    const HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll");
    if (!kernel32)
        return NULL;
    const PFN_LOADLIBRARYA pfn = (PFN_LOADLIBRARYA)GetProcAddress(kernel32, "LoadLibraryA");
    if (!pfn)
        return NULL;

    const SIZE_T len = strlen(name) + 1;
    BYTE* remote = (BYTE*)VirtualAllocEx(proc, NULL, len + 8 + 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!remote)
        return NULL;

    BYTE* remoteName = remote;
    BYTE* remoteOut = remote + len;
    BYTE* code = remote + len + 8;

    HMODULE base = NULL;
    if (WriteProcessMemory(proc, remoteName, name, len, NULL)) {
        // mov rax,pfn ; sub rsp,0x28 ; mov rcx,remoteName ; call rax ;
        // mov rcx,remoteOut ; mov [rcx],rax ; add rsp,0x28 ; xor eax,eax ; ret
        // sub rsp,0x28 keeps the stack 16-byte aligned at the call, which
        // LoadLibraryA requires - without it the target can crash inside ntdll.
        BYTE stub[64];
        SIZE_T n = 0;

        stub[n++] = 0x48;
        stub[n++] = 0xB8;
        memcpy(stub + n, &pfn, 8);
        n += 8;
        stub[n++] = 0x48;
        stub[n++] = 0x83;
        stub[n++] = 0xEC;
        stub[n++] = 0x28;
        stub[n++] = 0x48;
        stub[n++] = 0xB9;
        memcpy(stub + n, &remoteName, 8);
        n += 8;
        stub[n++] = 0xFF;
        stub[n++] = 0xD0;
        stub[n++] = 0x48;
        stub[n++] = 0xB9;
        memcpy(stub + n, &remoteOut, 8);
        n += 8;
        stub[n++] = 0x48;
        stub[n++] = 0x89;
        stub[n++] = 0x01;
        stub[n++] = 0x48;
        stub[n++] = 0x83;
        stub[n++] = 0xC4;
        stub[n++] = 0x28;
        stub[n++] = 0x31;
        stub[n++] = 0xC0;
        stub[n++] = 0xC3;

        if (WriteProcessMemory(proc, code, stub, n, NULL)) {
            HANDLE th = CreateRemoteThread(proc, NULL, 0, (LPTHREAD_START_ROUTINE)code, NULL, 0, NULL);
            if (th) {
                WaitForSingleObject(th, 15000);
                ULONG64 value = 0;
                if (ReadProcessMemory(proc, remoteOut, &value, sizeof(value), NULL))
                    base = (HMODULE)(ULONG_PTR)value;
                CloseHandle(th);
            }
        }
    }

    VirtualFreeEx(proc, remote, 0, MEM_RELEASE);
    return base;
}

// Takes one forwarder string ("DLL.Func" or "DLL.#123"), extracts the DLL part,
// dedupes it and preloads it into the target under its own name.
static void AddForwarder(HANDLE proc, const char* fwdString, std::vector<ARCTIC_FWD_ENTRY>& fwds) {
    char dll[ARCTIC_FWD_NAME];
    size_t n = 0;

    while (fwdString[n] && fwdString[n] != '.' && n + 1 < sizeof(dll)) {
        dll[n] = fwdString[n];
        ++n;
    }
    if (!fwdString[n] || fwdString[n] != '.')
        return;

    if (n < 4 || _stricmp(dll + n - 4, ".dll") != 0) {
        if (n + 5 >= sizeof(dll))
            return;
        dll[n++] = '.';
        dll[n++] = 'd';
        dll[n++] = 'l';
        dll[n++] = 'l';
    }
    dll[n] = 0;

    for (size_t k = 0; k < fwds.size(); ++k)
        if (!_stricmp(fwds[k].Name, dll))
            return;
    if (fwds.size() >= ARCTIC_MAX_FWD)
        return;

    ARCTIC_FWD_ENTRY entry;
    memset(&entry, 0, sizeof(entry));
    strncpy_s(entry.Name, sizeof(entry.Name), dll, _TRUNCATE);
    entry.Base = (ULONG64)(ULONG_PTR)RemoteLoadLibrary(proc, dll);
    fwds.push_back(entry);

    if (!entry.Base)
        wprintf(L"  forwarder FAILED: %S\n", dll);
}

// A forwarder is an export whose RVA lands inside its own module's export
// directory. The forwarder strings live in the *imported* modules, not in the DLL
// being mapped, so each import has to be opened from disk and walked.
static void PreloadForwardersOf(HANDLE proc, const char* moduleName, std::vector<ARCTIC_FWD_ENTRY>& fwds) {
    wchar_t wname[MAX_PATH];
    wchar_t path[MAX_PATH];

    if (!MultiByteToWideChar(CP_ACP, 0, moduleName, -1, wname, MAX_PATH))
        return;
    if (!SearchPathW(NULL, wname, L".dll", MAX_PATH, path, NULL))
        return;

    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return;

    HANDLE m = CreateFileMappingW(f, NULL, PAGE_READONLY | SEC_IMAGE, 0, 0, NULL);
    const BYTE* img = m ? (const BYTE*)MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0) : NULL;

    if (img) {
        const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)img;
        if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
            const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(img + dos->e_lfanew);
            if (nt->Signature == IMAGE_NT_SIGNATURE) {
                const IMAGE_DATA_DIRECTORY& edir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];

                if (edir.VirtualAddress && edir.Size) {
                    const IMAGE_EXPORT_DIRECTORY* ex = (const IMAGE_EXPORT_DIRECTORY*)(img + edir.VirtualAddress);
                    const ULONG* funcs = (const ULONG*)(img + ex->AddressOfFunctions);

                    for (ULONG i = 0; i < ex->NumberOfFunctions; ++i) {
                        const ULONG rva = funcs[i];
                        if (!rva)
                            continue;
                        if (rva < edir.VirtualAddress || rva >= edir.VirtualAddress + edir.Size)
                            continue;
                        AddForwarder(proc, (const char*)img + rva, fwds);
                    }
                }
            }
        }
        UnmapViewOfFile(img);
    }

    if (m)
        CloseHandle(m);
    CloseHandle(f);
}

// Walks the DLL's import table and loads every descriptor into the target, then
// preloads every forwarder target those modules name. SEC_IMAGE mapping here means
// RVAs are directly valid and no DllMain runs.
static int PreloadImports(HANDLE proc, const wchar_t* dllPath, std::vector<ULONG64>& bases,
                          std::vector<ARCTIC_FWD_ENTRY>& fwds) {
    HANDLE f = CreateFileW(dllPath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        wprintf(L"cannot open dll: %lu\n", GetLastError());
        return -1;
    }

    HANDLE m = CreateFileMappingW(f, NULL, PAGE_READONLY | SEC_IMAGE, 0, 0, NULL);
    const BYTE* img = m ? (const BYTE*)MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0) : NULL;
    if (!img) {
        wprintf(L"cannot map dll: %lu\n", GetLastError());
        CloseHandle(f);
        if (m)
            CloseHandle(m);
        return -1;
    }

    int failed = 0;

    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)img;
    const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(img + dos->e_lfanew);

    if (dos->e_magic == IMAGE_DOS_SIGNATURE && nt->Signature == IMAGE_NT_SIGNATURE) {
        const IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];

        if (dir.VirtualAddress) {
            const IMAGE_IMPORT_DESCRIPTOR* desc = (const IMAGE_IMPORT_DESCRIPTOR*)(img + dir.VirtualAddress);

            for (; desc->Name; ++desc) {
                const char* name = (const char*)img + desc->Name;
                const HMODULE base = RemoteLoadLibrary(proc, name);
                bases.push_back((ULONG64)(ULONG_PTR)base);

                if (!base) {
                    ++failed;
                    wprintf(L"  preload FAILED: %S\n", name);
                }

                PreloadForwardersOf(proc, name, fwds);
            }
        }
    }

    UnmapViewOfFile(img);
    CloseHandle(m);
    CloseHandle(f);

    wprintf(L"preloaded %zu descriptors, %d failed, %zu forwarders\n", bases.size(), failed, fwds.size());
    return failed;
}

static int DoMap(HANDLE dev, const wchar_t* dll, const wchar_t* target) {
    wchar_t full[MAX_PATH], nt[MAX_PATH + 8];
    if (!GetFullPathNameW(dll, MAX_PATH, full, NULL)) {
        wprintf(L"bad path %s (%lu)\n", dll, GetLastError());
        return 3;
    }
    // NT path: ZwCreateFile in the driver needs \??\, not a bare drive path.
    swprintf_s(nt, L"\\??\\%s", full);

    DWORD pid = FindPid(target);
    if (!pid) {
        wprintf(L"process '%s' not found\n", target);
        return 4;
    }

    HANDLE proc = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
    if (!proc) {
        wprintf(L"OpenProcess %lu failed: %lu\n", pid, GetLastError());
        return 5;
    }

    std::vector<ULONG64> bases;
    std::vector<ARCTIC_FWD_ENTRY> fwds;
    if (PreloadImports(proc, full, bases, fwds) < 0) {
        CloseHandle(proc);
        return 5;
    }
    CloseHandle(proc);

    if (bases.size() > ARCTIC_MAX_BASES)
        bases.resize(ARCTIC_MAX_BASES);
    if (fwds.size() > ARCTIC_MAX_FWD)
        fwds.resize(ARCTIC_MAX_FWD);

    const ULONG pathChars = (ULONG)(wcslen(nt) * sizeof(WCHAR));
    const ULONG baseCount = (ULONG)bases.size();
    const ULONG fwdCount = (ULONG)fwds.size();

    const ULONG basesBytes = baseCount * (ULONG)sizeof(ULONG64);
    const ULONG fwdsBytes = fwdCount * (ULONG)sizeof(ARCTIC_FWD_ENTRY);

    const ULONG inSize = (ULONG)sizeof(ARCTIC_MAP_REQUEST) + basesBytes + fwdsBytes + pathChars + 2;

    BYTE* in = (BYTE*)calloc(1, inSize);
    if (!in)
        return 5;

    BYTE* pBases = in + sizeof(ARCTIC_MAP_REQUEST);
    BYTE* pFwds = pBases + basesBytes;
    BYTE* pPath = pFwds + fwdsBytes;

    PARCTIC_MAP_REQUEST req = (PARCTIC_MAP_REQUEST)in;
    req->ProcessId = pid;
    req->PathChars = pathChars;
    req->BaseCount = baseCount;
    req->FwdCount = fwdCount;

    memcpy(pBases, bases.data(), basesBytes);
    memcpy(pFwds, fwds.data(), fwdsBytes);
    memcpy(pPath, nt, pathChars);

    // METHOD_BUFFERED: the driver writes its response into the shared system
    // buffer, and the I/O manager copies it back into this output buffer.
    // Both buffers are required by the driver's size checks.
    ARCTIC_MAP_RESPONSE resp;
    memset(&resp, 0, sizeof(resp));
    DWORD returned = 0;

    BOOL ok = DeviceIoControl(dev, IOCTL_ARCTIC_MAP, in, inSize, &resp, sizeof(resp), &returned, NULL);
    DWORD gle = GetLastError();
    free(in);

    wprintf(L"pid %lu  ntstatus 0x%08X  base 0x%016llX  size 0x%X  ioctl=%d gle=%lu\n", pid, (unsigned)resp.Status,
            (unsigned long long)resp.Base, resp.MappedSize, ok, gle);

    // Check the NTSTATUS first: a rejected map fails the IRP, so !ok is true for
    // a clean rejection too and would otherwise be reported as an ioctl fault.
    // 0xC0000021 = already injected: the driver refuses a second live view.
    if (resp.Status == (NTSTATUS)0xC0000021L) {
        wprintf(L"cheat already injected into pid %lu\n", pid);
        return 8;
    }
    if (resp.Status != 0)
        return 7;
    if (!resp.Base) {
        wprintf(L"map returned no base\n");
        return 7;
    }
    if (!ok)
        return 6;

    SaveSession(pid, resp.Base, full);
    wprintf(L"mapped ok (session saved for --unmap)\n");
    return 0;
}

static int DoUnmap(HANDLE dev, const wchar_t* pidArg, const wchar_t* baseArg) {
    ARCTIC_UNMAP_REQUEST req;
    memset(&req, 0, sizeof(req));

    if (pidArg && baseArg) {
        req.ProcessId = (DWORD)_wtoi(pidArg);
        req.Base = _wcstoui64(baseArg, NULL, 16);
    } else {
        // No arguments: use the last successful map.
        if (!LoadSession(req.ProcessId, req.Base)) {
            wprintf(L"no session file - pass <pid> <base-hex> explicitly\n");
            return 8;
        }
        wprintf(L"using session: pid %lu base 0x%016llX\n", req.ProcessId, (unsigned long long)req.Base);
    }

    // FIX: the driver requires a non-null output buffer of at least
    // sizeof(ARCTIC_MAP_RESPONSE) or it rejects the IRP with
    // STATUS_BUFFER_TOO_SMALL. The old NULL/0 output meant unmap never ran.
    ARCTIC_MAP_RESPONSE resp;
    memset(&resp, 0, sizeof(resp));
    DWORD returned = 0;
    BOOL ok = DeviceIoControl(dev, IOCTL_ARCTIC_UNMAP, &req, sizeof(req), &resp, sizeof(resp), &returned, NULL);
    wprintf(L"unmap pid %lu base 0x%016llX ntstatus 0x%08X ioctl=%d gle=%lu\n", req.ProcessId,
            (unsigned long long)req.Base, (unsigned)resp.Status, ok, GetLastError());

    if (resp.Status != 0)
        return 7;
    if (!ok)
        return 6;
    wprintf(L"unmapped ok\n");
    return 0;
}

static int DoUnload(HANDLE dev) {
    // FIX: the driver requires a non-null INPUT buffer (it checks !input and
    // rejects with STATUS_BUFFER_TOO_SMALL) and an output buffer of at least
    // sizeof(ARCTIC_MAP_RESPONSE). The old NULL,0 input meant unload never ran.
    BYTE dummy[sizeof(ARCTIC_MAP_RESPONSE)] = {0};
    ARCTIC_MAP_RESPONSE resp;
    memset(&resp, 0, sizeof(resp));

    DWORD returned = 0;
    BOOL ok = DeviceIoControl(dev, IOCTL_ARCTIC_UNLOAD, dummy, sizeof(dummy), &resp, sizeof(resp), &returned, NULL);
    wprintf(L"unload ntstatus 0x%08X ioctl=%d gle=%lu\n", (unsigned)resp.Status, ok, GetLastError());
    if (resp.Status != 0)
        return 7;
    if (!ok)
        return 6;
    wprintf(L"driver unloaded, all views unmapped\n");
    return 0;
}

// ---------------------------------------------------------------------------
// Optional SCM path: lets a shipped package load the driver without kdmapper.
// Requires the .sys to be signed (attestation) on customer machines.
// ---------------------------------------------------------------------------
static int StartServicePath(const wchar_t* sysArg) {
    wchar_t sys[MAX_PATH];
    if (!GetFullPathNameW(sysArg, MAX_PATH, sys, NULL)) {
        wprintf(L"bad driver path %s\n", sysArg);
        return 9;
    }
    if (GetFileAttributesW(sys) == INVALID_FILE_ATTRIBUTES) {
        wprintf(L"driver file not found: %s\n", sys);
        return 9;
    }

    SC_HANDLE scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_ALL_ACCESS);
    if (!scm) {
        wprintf(L"OpenSCManager failed: %lu\n", GetLastError());
        return 9;
    }

    SC_HANDLE svc = OpenServiceW(scm, L"ArcticMapper", SERVICE_ALL_ACCESS);
    if (!svc) {
        svc = CreateServiceW(scm, L"ArcticMapper", L"ArcticMapper", SERVICE_ALL_ACCESS, SERVICE_KERNEL_DRIVER,
                             SERVICE_DEMAND_START, SERVICE_ERROR_NORMAL, sys, NULL, NULL, NULL, NULL, NULL);
        if (!svc) {
            wprintf(L"CreateService failed: %lu\n", GetLastError());
            CloseServiceHandle(scm);
            return 9;
        }
    }

    if (!StartServiceW(svc, 0, NULL)) {
        const DWORD err = GetLastError();
        if (err != ERROR_SERVICE_ALREADY_RUNNING) {
            wprintf(L"StartService failed: %lu\n", err);
            CloseServiceHandle(svc);
            CloseServiceHandle(scm);
            return 9;
        }
    }

    // Wait for the device object so a following map command finds it.
    for (int i = 0; i < 50; ++i) {
        HANDLE dev = OpenDevice();
        if (dev != INVALID_HANDLE_VALUE) {
            CloseHandle(dev);
            CloseServiceHandle(svc);
            CloseServiceHandle(scm);
            wprintf(L"service started, device ready\n");
            return 0;
        }
        Sleep(100);
    }

    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    wprintf(L"service started but device never appeared (driver load failed)\n");
    return 9;
}

static int StopServicePath() {
    SC_HANDLE scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_ALL_ACCESS);
    if (!scm) {
        wprintf(L"OpenSCManager failed: %lu\n", GetLastError());
        return 9;
    }
    SC_HANDLE svc = OpenServiceW(scm, L"ArcticMapper", SERVICE_ALL_ACCESS);
    if (!svc) {
        wprintf(L"service not installed\n");
        CloseServiceHandle(scm);
        return 9;
    }
    SERVICE_STATUS st = {0};
    ControlService(svc, SERVICE_CONTROL_STOP, &st);
    for (int i = 0; i < 50 && st.dwCurrentState != SERVICE_STOPPED; ++i) {
        Sleep(100);
        if (!QueryServiceStatus(svc, &st))
            break;
    }
    DeleteService(svc);
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    wprintf(L"service stopped and deleted\n");
    return 0;
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) {
        wprintf(L"usage: %s <dll> <exe|pid>\n", argv[0]);
        wprintf(L"       %s --unmap [pid base-hex]   (no args: use last session)\n", argv[0]);
        wprintf(L"       %s --unload\n", argv[0]);
        wprintf(L"       %s --start-service <sys>\n", argv[0]);
        wprintf(L"       %s --stop-service\n", argv[0]);
        return 1;
    }

    // Service commands manage the driver before the device exists.
    if (!_wcsicmp(argv[1], L"--start-service")) {
        if (!IsUserAdmin()) {
            wprintf(L"run as administrator\n");
            return 10;
        }
        return (argc >= 3) ? StartServicePath(argv[2]) : 9;
    }
    if (!_wcsicmp(argv[1], L"--stop-service")) {
        if (!IsUserAdmin()) {
            wprintf(L"run as administrator\n");
            return 10;
        }
        return StopServicePath();
    }

    if (!IsUserAdmin()) {
        wprintf(L"run as administrator\n");
        return 10;
    }

    HANDLE dev = OpenDevice();
    if (dev == INVALID_HANDLE_VALUE) {
        wprintf(L"open \\\\.\\ArcticMapper failed: %lu (driver not loaded - "
                L"use --start-service or map it first)\n",
                GetLastError());
        return 2;
    }

    int rc;
    if (!_wcsicmp(argv[1], L"--unload"))
        rc = DoUnload(dev);
    else if (!_wcsicmp(argv[1], L"--unmap"))
        rc = DoUnmap(dev, argc >= 4 ? argv[2] : NULL, argc >= 4 ? argv[3] : NULL);
    else if (argc >= 3)
        rc = DoMap(dev, argv[1], argv[2]);
    else
        rc = 1;

    CloseHandle(dev);
    return rc;
}
