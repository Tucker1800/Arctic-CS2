// loader.cpp - user-mode client for ArcticMapper.sys
#include <windows.h>
#include <winioctl.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdlib.h>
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
    void* remote = VirtualAllocEx(proc, NULL, len, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote) return NULL;

    HMODULE base = NULL;
    if (WriteProcessMemory(proc, remote, name, len, NULL))
    {
        HANDLE th = CreateRemoteThread(proc, NULL, 0,
            (LPTHREAD_START_ROUTINE)pfn, remote, 0, NULL);
        if (th)
        {
            WaitForSingleObject(th, 15000);
            DWORD code = 0;
            GetExitCodeThread(th, &code);
            base = (HMODULE)(ULONG_PTR)code;
            CloseHandle(th);
        }
    }

    VirtualFreeEx(proc, remote, 0, MEM_RELEASE);
    return base;
}

// Walks the DLL's import table, loads every descriptor into the target and records
// the base each one produced, in descriptor order. SEC_IMAGE mapping here means RVAs
// are directly valid and no DllMain runs.
static int PreloadImports(HANDLE proc, const wchar_t* dllPath, std::vector<ULONG64>& bases)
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
            }
        }
    }

    UnmapViewOfFile(img);
    CloseHandle(m);
    CloseHandle(f);

    wprintf(L"preloaded %zu descriptors, %d failed\n", bases.size(), failed);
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
    if (PreloadImports(proc, full, bases) < 0)
    {
        CloseHandle(proc);
        return 5;
    }
    CloseHandle(proc);

    if (bases.size() > ARCTIC_MAX_BASES)
        bases.resize(ARCTIC_MAX_BASES);

    const ULONG pathChars = (ULONG)(wcslen(nt) * sizeof(WCHAR));
    const ULONG baseCount = (ULONG)bases.size();

    const ULONG inSize = (ULONG)sizeof(ARCTIC_MAP_REQUEST) +
        baseCount * (ULONG)sizeof(ULONG64) + pathChars + 2;

    BYTE* in = (BYTE*)calloc(1, inSize);
    if (!in) return 5;

    PARCTIC_MAP_REQUEST req = (PARCTIC_MAP_REQUEST)in;
    req->ProcessId = pid;
    req->PathChars = pathChars;
    req->BaseCount = baseCount;
    memcpy(in + sizeof(ARCTIC_MAP_REQUEST), bases.data(), baseCount * sizeof(ULONG64));
    memcpy(in + sizeof(ARCTIC_MAP_REQUEST) + baseCount * sizeof(ULONG64), nt, pathChars);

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

    if (!ok) return 6;
    if (resp.Status != 0) return 7;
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

    int rc = (argc >= 5 && !_wcsicmp(argv[1], L"--unmap"))
        ? DoUnmap(dev, argv[2], argv[3])
        : DoMap(dev, argv[1], argv[2]);

    CloseHandle(dev);
    return rc;
}