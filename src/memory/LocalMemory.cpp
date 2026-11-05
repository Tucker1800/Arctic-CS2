#include "LocalMemory.hpp"
#include <windows.h>
#include <cstring>

namespace local_memory {
    namespace {

        constexpr std::size_t kMaxWrite = 0x10000;

        // Leaf and non-inlined: the __try frame must not be folded into a caller
        // holding objects with destructors, or the handler path stops unwinding.
        __declspec(noinline) bool copyIn(uintptr_t address, const void* source, std::size_t bytes) {
            if (!address || !source || !bytes || bytes > kMaxWrite) return false;
            __try {
                std::memcpy(reinterpret_cast<void*>(address), source, bytes);
                return true;
            }
            __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
        }

        __declspec(noinline) bool copyInProtected(uintptr_t address, const void* source, std::size_t bytes) {
            if (!address || !source || !bytes || bytes > kMaxWrite) return false;
            DWORD previous = 0;
            if (!VirtualProtect(reinterpret_cast<void*>(address), bytes, PAGE_READWRITE, &previous))
                return false;
            __try {
                std::memcpy(reinterpret_cast<void*>(address), source, bytes);
            }
            __except (EXCEPTION_EXECUTE_HANDLER) {
                DWORD ignored = 0;
                VirtualProtect(reinterpret_cast<void*>(address), bytes, previous, &ignored);
                return false;
            }
            DWORD ignored = 0;
            VirtualProtect(reinterpret_cast<void*>(address), bytes, previous, &ignored);
            return true;
        }

    } // namespace

    bool Write(uintptr_t address, const void* source, std::size_t bytes) {
        return copyIn(address, source, bytes);
    }

    bool WriteProtected(uintptr_t address, const void* source, std::size_t bytes) {
        return copyInProtected(address, source, bytes);
    }

} // namespace local_memory