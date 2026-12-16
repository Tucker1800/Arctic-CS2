#include "src/runtime/HookMemory.h"
#include <windows.h>
#include <cstddef>
#include <cstdint>

namespace {

    constexpr std::size_t kPoolReserve = 0x100000;   // 1 MB reserved, committed lazily
    constexpr std::size_t kPage = 0x1000;
    constexpr std::size_t kAlign = 16;

    volatile LONG gLock = 0;
    void Lock() { while (InterlockedCompareExchange(&gLock, 1, 0) != 0) YieldProcessor(); }
    void Unlock() { InterlockedExchange(&gLock, 0); }

    void* gBase = nullptr;
    std::uintptr_t gCursor = 0;      // next free byte
    std::uintptr_t gCommitted = 0;   // end of committed range
    std::uintptr_t gProtected = 0;   // end of range already flipped to RX

    DWORD ImageSize(const void* base) {
        const auto* dos = static_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(
            reinterpret_cast<const BYTE*>(base) + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;
        return nt->OptionalHeader.SizeOfImage;
    }

    void* AllocAligned(std::size_t size, std::size_t alignment) {
        if (!size) return nullptr;
        if (alignment < kAlign) alignment = kAlign;

        Lock();
        if (!gBase) { Unlock(); return nullptr; }

        const auto base = reinterpret_cast<std::uintptr_t>(gBase);
        const auto aligned = (gCursor + alignment - 1) & ~(std::uintptr_t(alignment) - 1);
        const auto next = aligned + size;
        if (next - base > kPoolReserve) { Unlock(); return nullptr; }

        // Commit through the end, page aligned. RWX here: the caller writes
        // immediately after this returns.
        const auto commitEnd = (next + kPage - 1) & ~std::uintptr_t(kPage - 1);
        if (commitEnd > gCommitted) {
            if (!VirtualAlloc(reinterpret_cast<void*>(gCommitted), commitEnd - gCommitted,
                MEM_COMMIT, PAGE_EXECUTE_READWRITE)) {
                Unlock();
                return nullptr;
            }
            gCommitted = commitEnd;
        }

        auto* result = reinterpret_cast<void*>(aligned);
        gCursor = next;
        Unlock();
        return result;
    }

} // namespace

int ArcticHookPoolReserve(void* imageBase, unsigned long imageSize) {
    Lock();
    if (gBase) { Unlock(); return 1; }
    if (!imageBase) { Unlock(); return 0; }

    const DWORD size = imageSize ? imageSize : ImageSize(imageBase);
    if (!size) { Unlock(); return 0; }

    // First 64 KB boundary past the image, then walk forward until a reservation
    // sticks. The image's own tail is often followed by another module.
    const auto start = (reinterpret_cast<std::uintptr_t>(imageBase) + size + 0xFFFF) &
        ~std::uintptr_t(0xFFFF);
    for (std::uintptr_t p = start; p < start + 0x10000000; p += 0x10000) {
        auto* got = VirtualAlloc(reinterpret_cast<void*>(p), kPoolReserve,
            MEM_RESERVE, PAGE_NOACCESS);
        if (!got) continue;
        gBase = got;
        gCursor = reinterpret_cast<std::uintptr_t>(got);
        gCommitted = gCursor;
        gProtected = gCursor;
        Unlock();
        return 1;
    }
    Unlock();
    return 0;
}

void* ArcticHookAlloc(size_t size) {
    return AllocAligned(size, kAlign);
}

void* ArcticHookAllocAligned(size_t size, size_t alignment) {
    return AllocAligned(size, alignment);
}

int ArcticHookPoolOwns(const void* p) {
    if (!gBase || !p) return 0;
    const auto v = reinterpret_cast<std::uintptr_t>(p);
    const auto base = reinterpret_cast<std::uintptr_t>(gBase);
    return v >= base && v < base + kPoolReserve;
}

void ArcticHookPoolStats(size_t* used, size_t* committed) {
    Lock();
    const auto base = reinterpret_cast<std::uintptr_t>(gBase);
    if (used) *used = gBase ? gCursor - base : 0;
    if (committed) *committed = gBase ? gCommitted - base : 0;
    Unlock();
}

int ArcticHookPoolMakeWritable(void* p, size_t size) {
    if (!ArcticHookPoolOwns(p) || !size) return 0;
    DWORD old = 0;
    return VirtualProtect(p, size, PAGE_EXECUTE_READWRITE, &old) ? 1 : 0;
}

int ArcticHookPoolMakeExecutable(void) {

    Lock();
    if (!gBase) { Unlock(); return 3; }

    // Keep the live page writable. Blocks are handed out a page at a time, so the
    // page just below the cursor is the one still being filled.
    const auto live = gCursor > kPage ? gCursor - kPage : 0;
    const auto limit = live & ~std::uintptr_t(kPage - 1);
    if (limit <= gProtected) { Unlock(); return 2; }

    DWORD old = 0;
    const BOOL ok = VirtualProtect(reinterpret_cast<void*>(gProtected),
        limit - gProtected, PAGE_EXECUTE_READ, &old);
    if (ok) gProtected = limit;
    Unlock();
    return ok ? 1 : 0;
}

int ArcticHookHardenAllocation(void* p) {
    if (!p) return 0;
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(p, &mbi, sizeof mbi) != sizeof mbi) return 0;
    if (mbi.State != MEM_COMMIT || mbi.Type != MEM_PRIVATE) return 0;

    // The trampoline sits in its own private allocation. VirtualQuery hands us
    // exactly that range, so no uncommitted page is ever in the request.
    DWORD old = 0;
    if (!VirtualProtect(mbi.BaseAddress, mbi.RegionSize, PAGE_EXECUTE_READ, &old)) return 0;
    return old == PAGE_EXECUTE_READ ? 2 : 1;
}

void ArcticHookPoolRelease(void) {
    Lock();
    if (gBase) {
        VirtualFree(gBase, 0, MEM_RELEASE);
        gBase = nullptr;
        gCursor = gCommitted = gProtected = 0;
    }
    Unlock();
}