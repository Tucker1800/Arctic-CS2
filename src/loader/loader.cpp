// loader.cpp - user-mode client for ArcticMapper.sys
#include <windows.h>
#include <winioctl.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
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

    const ULONG pathChars = (ULONG)(wcslen(nt) * sizeof(WCHAR));
    ULONG inSize = (ULONG)sizeof(ARCTIC_MAP_REQUEST) + 4;
    if (inSize < 8 + pathChars) inSize = 8 + pathChars;
    BYTE* in = (BYTE*)calloc(1, inSize);
    if (!in) return 5;

    PARCTIC_MAP_REQUEST req = (PARCTIC_MAP_REQUEST)in;
    req->ProcessId = pid;
    req->PathChars = pathChars;
    memcpy(req->Path, nt, pathChars);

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

    if (resp.Status != 0) return 6;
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
    LONG status = 0;
    BOOL ok = DeviceIoControl(dev, IOCTL_ARCTIC_UNMAP, &req, sizeof(req),
        NULL, 0, &returned, NULL);
    wprintf(L"unmap pid %lu base 0x%016llX ioctl=%d gle=%lu\n",
        req.ProcessId, (unsigned long long)req.Base, ok, GetLastError());
    (void)status;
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