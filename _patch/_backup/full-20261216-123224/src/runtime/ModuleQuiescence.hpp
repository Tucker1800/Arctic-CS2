#pragma once
#include <windows.h>
struct ModuleDrainDiagnostic {
    const char* reason = "not attempted";
    DWORD threadId = 0;
    DWORD error = 0;
    DWORD depth = 0;
    DWORD64 instruction = 0;
    DWORD64 stack = 0;
    DWORD attempts = 0;
};
// Only call after hooks and window callbacks have been disconnected.
// The calling shutdown worker is deliberately excluded: it must exit before
// the owner releases the loader reference. All other DLL workers must be joined.
bool WaitForModuleCallbacks(HMODULE module, DWORD timeoutMs, ModuleDrainDiagnostic* diagnostic = nullptr);
