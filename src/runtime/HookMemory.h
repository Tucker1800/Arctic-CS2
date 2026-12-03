#pragma once
#include <stddef.h>

// C-compatible: MinHook's sources are C and include this directly.
#ifdef __cplusplus
extern "C" {
#endif

    // Reserve the pool immediately after the image. Reads SizeOfImage itself.
    // Returns 1 on success. Idempotent.
    int   ArcticHookPoolReserve(void* imageBase, unsigned long imageSize);
    // 16-byte aligned bump allocation. Commits as it goes, RWX.
    void* ArcticHookAlloc(size_t size);
    // Page-aligned variant: the block allocator needs whole pages.
    void* ArcticHookAllocAligned(size_t size, size_t alignment);
    // True when the pointer came from the pool, so it must not be VirtualFree'd.
    int   ArcticHookPoolOwns(const void* p);
    // Bytes used and committed. Used proves the pool is actually in service.
    void  ArcticHookPoolStats(size_t* used, size_t* committed);
    // Harden every page that is no longer the live allocation page to RX.
    // 1 = hardened, 2 = nothing new, 3 = pool not reserved, 0 = failed.
    int   ArcticHookPoolMakeExecutable(void);
    void  ArcticHookPoolRelease(void);
    // Re-open a range for writing. Called when a hardened block is reused.
    int   ArcticHookPoolMakeWritable(void* p, size_t size);
    // Harden the whole private allocation containing p to RX. Covers trampolines
    // MinHook allocated outside the pool. 1 = hardened, 2 = already RX,
    // 0 = not a committed private page.
    int   ArcticHookHardenAllocation(void* p);

#ifdef __cplusplus
}
#endif