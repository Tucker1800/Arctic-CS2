#pragma once
#include "../win32_mocks/windows.h"
#ifndef _MSC_VER
#define __fastcall
#endif
#ifndef _M_X64
#define _M_X64 100
#endif
#define WINAPI
using VOID = void;
using LPCWSTR = const wchar_t*;
using LPCSTR = const char*;
struct MEMORY_BASIC_INFORMATION { void* BaseAddress; SIZE_T RegionSize; DWORD State, Protect; };
constexpr DWORD MEM_COMMIT=0x1000, PAGE_GUARD=0x100, PAGE_NOACCESS=1;
constexpr DWORD PAGE_EXECUTE_READ=0x20, PAGE_EXECUTE_READWRITE=0x40, PAGE_EXECUTE_WRITECOPY=0x80;
constexpr int VK_SPACE=0x20;
SIZE_T VirtualQuery(const void*, MEMORY_BASIC_INFORMATION*, SIZE_T);
HWND GetForegroundWindow();
short GetAsyncKeyState(int);
