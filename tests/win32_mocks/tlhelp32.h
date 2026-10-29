#pragma once
#include "windows.h"
#define TH32CS_SNAPMODULE 8
#define TH32CS_SNAPMODULE32 16
struct MODULEENTRY32W { DWORD dwSize; unsigned char* modBaseAddr; wchar_t szModule[256]; };
extern "C" { HANDLE CreateToolhelp32Snapshot(DWORD,DWORD); BOOL Module32FirstW(HANDLE,MODULEENTRY32W*); BOOL Module32NextW(HANDLE,MODULEENTRY32W*); }
