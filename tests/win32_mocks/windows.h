#pragma once
#include <cstddef>
#include <cstdint>
using HANDLE=void*; using HWND=void*; using DWORD=unsigned long; using SIZE_T=std::size_t; using LPCVOID=const void*; using LPVOID=void*; using ULONGLONG=unsigned long long; using BOOL=int;
using HMODULE=void*;
#define GetCurrentProcessId MockGetCurrentProcessId
#define GetModuleHandleW MockGetModuleHandleW
extern "C" { DWORD GetCurrentProcessId(); HMODULE GetModuleHandleW(const wchar_t*); }
#define FALSE 0
#define WAIT_TIMEOUT 258
#define PROCESS_VM_READ 0x10
#define PROCESS_VM_WRITE 0x20
#define PROCESS_VM_OPERATION 0x08
#define PROCESS_QUERY_LIMITED_INFORMATION 0x1000
#define SYNCHRONIZE 0x100000
#define INVALID_HANDLE_VALUE ((HANDLE)-1)
#define CloseHandle MockCloseHandle
#define ReadProcessMemory MockReadProcessMemory
#define WriteProcessMemory MockWriteProcessMemory
#define WaitForSingleObject MockWaitForSingleObject
#define IsWindow MockIsWindow
#define GetWindowThreadProcessId MockGetWindowThreadProcessId
#define OpenProcess MockOpenProcess
#define GetTickCount64 MockGetTickCount64
extern "C" { BOOL CloseHandle(HANDLE); BOOL ReadProcessMemory(HANDLE,LPCVOID,void*,SIZE_T,SIZE_T*); BOOL WriteProcessMemory(HANDLE,LPVOID,const void*,SIZE_T,SIZE_T*); unsigned long WaitForSingleObject(HANDLE,DWORD); BOOL IsWindow(HWND); DWORD GetWindowThreadProcessId(HWND,DWORD*); HANDLE OpenProcess(DWORD,BOOL,DWORD); ULONGLONG GetTickCount64(); }


using HRSRC=void*; using HGLOBAL=void*;
#define MAKEINTRESOURCEW(x) ((const wchar_t*)(uintptr_t)(x))
#define RT_RCDATA MAKEINTRESOURCEW(10)
inline HRSRC FindResourceW(HMODULE,const wchar_t*,const wchar_t*){return nullptr;}
inline HGLOBAL LoadResource(HMODULE,HRSRC){return nullptr;}
inline void* LockResource(HGLOBAL){return nullptr;}
inline DWORD SizeofResource(HMODULE,HRSRC){return 0;}
