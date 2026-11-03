#include "windows.h"
struct MEMORY_BASIC_INFORMATION { void* AllocationBase; };
inline DWORD GetEnvironmentVariableW(const wchar_t*,wchar_t*,DWORD){return 0;}
inline SIZE_T VirtualQuery(const void*,MEMORY_BASIC_INFORMATION*,SIZE_T){return 0;}
inline DWORD GetModuleFileNameW(HMODULE,wchar_t*,DWORD){return 0;}
inline BOOL QueryFullProcessImageNameW(HANDLE,DWORD,wchar_t*,DWORD*){return FALSE;}
inline HANDLE GetCurrentThread(){return nullptr;}
inline BOOL SetThreadPriority(HANDLE,int){return 1;}
constexpr int THREAD_PRIORITY_BELOW_NORMAL=-1;
