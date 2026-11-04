#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>

// src/memory/LocalMemory.hpp
namespace local_memory {
#ifdef ARCTIC_MOCK_MEMORY
bool Read(uintptr_t address, void* destination, size_t size);
bool Write(uintptr_t address, const void* source, size_t size);
#else

// Only access violations are expected from stale game pointers. Do not swallow
// unrelated exceptions or change page protection to force a write to succeed.
inline int Filter(DWORD code) {
    return code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_IN_PAGE_ERROR
        ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH;
}
__declspec(noinline) inline bool Copy(void* destination, const void* source, size_t size) {
    if (!destination || !source || !size) return false;
    __try { std::memcpy(destination, source, size); return true; }
    __except (Filter(GetExceptionCode())) { return false; }
}
inline bool Read(uintptr_t address, void* destination, size_t size) {
    return Copy(destination, reinterpret_cast<const void*>(address), size);
}
inline bool Write(uintptr_t address, const void* source, size_t size) {
    return Copy(reinterpret_cast<void*>(address), source, size);
}
#endif
}
