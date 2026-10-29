#pragma once
#include <windows.h>
// Only call after hooks and window callbacks have been disconnected.
bool WaitForModuleCallbacks(HMODULE module, DWORD timeoutMs);
