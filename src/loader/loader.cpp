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

static DWORD FindPid(const wchar_t* arg)
{
    DWORD pid = (DWORD)_wtoi(arg);
    if (pid) return pid;

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;

    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    DWORD found = 0;

    if (Process32FirstW(snap, &pe))
    {
        do
        {
            if (!_wcsicmp(pe.szExeFile, arg))
            {
                found = pe.th32ProcessID;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

static HANDLE OpenDevice()
{
    return CreateFileW(L"\\\\.\\ArcticMapper", GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
        OPEN_EXISTING, 0, NULL);
}

// Runs LoadLibraryA on a real thread inside the target and returns the base it
// produced. The kernel never runs the loader itself, so a missing import module -
// or an apiset name, which resolves to its host and never enters the module list -
// has to be brought in from out here. The base is what the driver needs, because
// an apiset name cannot be looked up by name afterwards.
static HMODULE RemoteLoadLibrary(HANDLE proc, const char* name)
{
    typedef HMODULE(WINAPI* PFN_LOADLIBRARYA)(LPCSTR);

    const HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll");
    if (!kernel32) return NULL;
    const PFN_LOADLIBRARYA pfn = (PFN_LOADLIBRARYA)GetProcAddress(kernel32, "LoadLibraryA");
    if (!pfn) return NULL;

    const SIZE_T len = strlen(name) + 1;
    BYTE* remote = (BYTE*)VirtualAllocEx(proc, NULL, len + 8 + 64,
        MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!remote) return NULL;

    BYTE* remoteName = remote;
    BYTE* remoteOut = remote + len;
    BYTE* code = remote + len + 8;

    HMODULE base = NULL;
    if (WriteProcessMemory(proc, remoteName, name, len, NULL))
    {
        // mov rax,pfn ; sub rsp,0x28 ; mov rcx,remoteName ; call rax ;
        // mov rcx,remoteOut ; mov [rcx],rax ; add rsp,0x28 ; xor eax,eax ; ret
        BYTE stub[64];
        SIZE_T n = 0;

        stub[n++] = 0x48; stub[n++] = 0xB8;
        memcpy(stub + n, &pfn, 8); n += 8;
        stub[n++] = 0x48; stub[n++] = 0x83; stub[n++] = 0xEC; stub[n++] = 0x28;
        stub[n++] = 0x48; stub[n++] = 0xB9;
        memcpy(stub + n, &remoteName, 8); n += 8;
        stub[n++] = 0xFF; stub[n++] = 0xD0;
        stub[n++] = 0x48; stub[n++] = 0xB9;
        memcpy(stub + n, &remoteOut, 8); n += 8;
        stub[n++] = 0x48; stub[n++] = 0x89; stub[n++] = 0x01;
        stub[n++] = 0x48; stub[n++] = 0x83; stub[n++] = 0xC4; stub[n++] = 0x28;
        stub[n++] = 0x31; stub[n++] = 0xC0;
        stub[n++] = 0xC3;

        if (WriteProcessMemory(proc, code, stub, n, NULL))
        {
            HANDLE th = CreateRemoteThread(proc, NULL, 0,
                (LPTHREAD_START_ROUTINE)code, NULL, 0, NULL);
            if (th)
            {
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
static void AddForwarder(HANDLE proc, const char* fwdString, std::vector<ARCTIC_FWD_ENTRY>& fwds)
{
    char dll[ARCTIC_FWD_NAME];
    size_t n = 0;

    while (fwdString[n] && fwdString[n] != '.' && n + 1 < sizeof(dll))
    {
        dll[n] = fwdString[n];
        ++n;
    }
    if (!fwdString[n] || fwdString[n] != '.') return;

    if (n < 4 || _stricmp(dll + n - 4, ".dll") != 0)
    {
        if (n + 5 >= sizeof(dll)) return;
        dll[n++] = '.'; dll[n++] = 'd'; dll[n++] = 'l'; dll[n++] = 'l';
    }
    dll[n] = 0;

    for (size_t k = 0; k < fwds.size(); ++k)
        if (!_stricmp(fwds[k].Name, dll)) return;
    if (fwds.size() >= ARCTIC_MAX_FWD) return;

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
static void PreloadForwardersOf(HANDLE proc, const char* moduleName,
    std::vector<ARCTIC_FWD_ENTRY>& fwds)
{
    wchar_t wname[MAX_PATH];
    wchar_t path[MAX_PATH];

    if (!MultiByteToWideChar(CP_ACP, 0, moduleName, -1, wname, MAX_PATH)) return;
    if (!SearchPathW(NULL, wname, L".dll", MAX_PATH, path, NULL)) return;

    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;

    HANDLE m = CreateFileMappingW(f, NULL, PAGE_READONLY | SEC_IMAGE, 0, 0, NULL);
    const BYTE* img = m ? (const BYTE*)MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0) : NULL;

    if (img)
    {
        const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)img;
        if (dos->e_magic == IMAGE_DOS_SIGNATURE)
        {
            const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(img + dos->e_lfanew);
            if (nt->Signature == IMAGE_NT_SIGNATURE)
            {
                const IMAGE_DATA_DIRECTORY& edir =
                    nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];

                if (edir.VirtualAddress && edir.Size)
                {
                    const IMAGE_EXPORT_DIRECTORY* ex =
                        (const IMAGE_EXPORT_DIRECTORY*)(img + edir.VirtualAddress);
                    const ULONG* funcs = (const ULONG*)(img + ex->AddressOfFunctions);

                    for (ULONG i = 0; i < ex->NumberOfFunctions; ++i)
                    {
                        const ULONG rva = funcs[i];
                        if (!rva) continue;
                        if (rva < edir.VirtualAddress || rva >= edir.VirtualAddress + edir.Size) continue;
                        AddForwarder(proc, (const char*)img + rva, fwds);
                    }
                }
            }
        }
        UnmapViewOfFile(img);
    }

    if (m) CloseHandle(m);
    CloseHandle(f);
}

// Walks the DLL's import table and loads every descriptor into the target, then
// preloads every forwarder target those modules name. SEC_IMAGE mapping here means
// RVAs are directly valid and no DllMain runs.
static int PreloadImports(HANDLE proc, const wchar_t* dllPath,
    std::vector<ULONG64>& bases, std::vector<ARCTIC_FWD_ENTRY>& fwds)
{
    HANDLE f = CreateFileW(dllPath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
    {
        wprintf(L"cannot open dll: %lu\n", GetLastError());
        return -1;
    }

    HANDLE m = CreateFileMappingW(f, NULL, PAGE_READONLY | SEC_IMAGE, 0, 0, NULL);
    const BYTE* img = m ? (const BYTE*)MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0) : NULL;
    if (!img)
    {
        wprintf(L"cannot map dll: %lu\n", GetLastError());
        CloseHandle(f);
        if (m) CloseHandle(m);
        return -1;
    }

    int failed = 0;

    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)img;
    const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(img + dos->e_lfanew);

    if (dos->e_magic == IMAGE_DOS_SIGNATURE && nt->Signature == IMAGE_NT_SIGNATURE)
    {
        const IMAGE_DATA_DIRECTORY& dir =
            nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];

        if (dir.VirtualAddress)
        {
            const IMAGE_IMPORT_DESCRIPTOR* desc =
                (const IMAGE_IMPORT_DESCRIPTOR*)(img + dir.VirtualAddress);

            for (; desc->Name; ++desc)
            {
                const char* name = (const char*)img + desc->Name;
                const HMODULE base = RemoteLoadLibrary(proc, name);
                bases.push_back((ULONG64)(ULONG_PTR)base);

                if (!base)
                {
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

    wprintf(L"preloaded %zu descriptors, %d failed, %zu forwarders\n",
        bases.size(), failed, fwds.size());
    return failed;
}

static int DoMap(HANDLE dev, const wchar_t* dll, const wchar_t* target)
{
    wchar_t full[MAX_PATH], nt[MAX_PATH + 8];
    if (!GetFullPathNameW(dll, MAX_PATH, full, NULL))
    {
        wprintf(L"bad path %s (%lu)\n", dll, GetLastError());
        return 3;
    }
    swprintf_s(nt, L"\\??\\%s", full);

    DWORD pid = FindPid(target);
    if (!pid)
    {
        wprintf(L"process '%s' not found\n", target);
        return 4;
    }

    HANDLE proc = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
    if (!proc)
    {
        wprintf(L"OpenProcess %lu failed: %lu\n", pid, GetLastError());
        return 5;
    }

    std::vector<ULONG64> bases;
    std::vector<ARCTIC_FWD_ENTRY> fwds;
    if (PreloadImports(proc, full, bases, fwds) < 0)
    {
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

    const ULONG inSize = (ULONG)sizeof(ARCTIC_MAP_REQUEST) + basesBytes + fwdsBytes +
        pathChars + 2;

    BYTE* in = (BYTE*)calloc(1, inSize);
    if (!in) return 5;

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

    ARCTIC_MAP_RESPONSE resp;
    memset(&resp, 0, sizeof(resp));
    DWORD returned = 0;

    BOOL ok = DeviceIoControl(dev, IOCTL_ARCTIC_MAP, in, inSize,
        &resp, sizeof(resp), &returned, NULL);
    DWORD gle = GetLastError();
    free(in);

    wprintf(L"pid %lu  ntstatus 0x%08X  base 0x%016llX  size 0x%X  ioctl=%d gle=%lu\n",
        pid, (unsigned)resp.Status, (unsigned long long)resp.Base,
        resp.MappedSize, ok, gle);

    // Check the NTSTATUS first: a rejected map fails the IRP, so !ok is true for
    // a clean rejection too and would otherwise be reported as an ioctl fault.
    if (resp.Status != 0) return 7;
    if (!resp.Base) { wprintf(L"map returned no base\n"); return 7; }
    if (!ok) return 6;
    wprintf(L"mapped ok\n");
    return 0;
}

static int DoUnmap(HANDLE dev, const wchar_t* pidArg, const wchar_t* baseArg)
{
    ARCTIC_UNMAP_REQUEST req;
    req.ProcessId = (DWORD)_wtoi(pidArg);
    req.Reserved = 0;
    req.Base = _wcstoui64(baseArg, NULL, 16);

    DWORD returned = 0;
    BOOL ok = DeviceIoControl(dev, IOCTL_ARCTIC_UNMAP, &req, sizeof(req),
        NULL, 0, &returned, NULL);
    wprintf(L"unmap pid %lu base 0x%016llX ioctl=%d gle=%lu\n",
        req.ProcessId, (unsigned long long)req.Base, ok, GetLastError());
    return ok ? 0 : 7;
}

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
        rc = 1;

    CloseHandle(dev);
    return rc;
}