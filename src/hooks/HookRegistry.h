#pragma once
#include <cstdint>

struct HookRemovalResult {
    int disabled = 0;    // disabled by this call
    int removed = 0;     // actually unhooked by this call
    int alreadyGone = 0; // MH_ERROR_NOT_CREATED: someone else got there first
    int failed = 0;      // still registered -> image must stay mapped

    bool CanUnmap() const {
        return failed == 0;
    }
};

namespace hooks {
// The ONLY way to create a hook. Registers the target so removal is owned here.
// Returns the MH status so call sites keep their existing branching.
int RegisterCreate(void* target, void* detour, void** original);

int DisableAll();              // best-effort; leaves entries registered
HookRemovalResult RemoveAll(); // clears entries; failures stay registered for a retry
int LiveCount();
} // namespace hooks