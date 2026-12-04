#include "src/hooks/HookRegistry.h"
#include "third_party/minhook/include/MinHook.h"

namespace {
constexpr int kMaxHooks = 64;
SRWLOCK gLock = SRWLOCK_INIT;
void* gTargets[kMaxHooks]{};
int gCount = 0;

// caller holds gLock
bool PushUnique(void* t) {
    for (int i = 0; i < gCount; ++i)
        if (gTargets[i] == t)
            return true;
    if (gCount >= kMaxHooks)
        return false;
    gTargets[gCount++] = t;
    return true;
}
} // namespace

int hooks::RegisterCreate(void* target, void* detour, void** original) {
    AcquireSRWLockExclusive(&gLock);
    const MH_STATUS st = MH_CreateHook(target, detour, original);
    // ALREADY_CREATED still means a live record exists -> we own its removal.
    if (st == MH_OK || st == MH_ERROR_ALREADY_CREATED)
        PushUnique(target);
    ReleaseSRWLockExclusive(&gLock);
    return static_cast<int>(st);
}

int hooks::DisableAll() {
    AcquireSRWLockExclusive(&gLock);
    void* local[kMaxHooks];
    const int n = gCount;
    for (int i = 0; i < n; ++i)
        local[i] = gTargets[i];
    ReleaseSRWLockExclusive(&gLock);

    int ok = 0;
    for (int i = 0; i < n; ++i)
        if (MH_DisableHook(local[i]) == MH_OK)
            ++ok;
    return ok;
}

HookRemovalResult hooks::RemoveAll() {
    HookRemovalResult r{};

    // Snapshot and clear up front: a reentrant call sees an empty registry
    // and cannot produce NOT_CREATED against entries this pass is holding.
    AcquireSRWLockExclusive(&gLock);
    void* local[kMaxHooks];
    const int n = gCount;
    for (int i = 0; i < n; ++i)
        local[i] = gTargets[i];
    gCount = 0;
    ReleaseSRWLockExclusive(&gLock);

    for (int i = 0; i < n; ++i) {
        switch (MH_RemoveHook(local[i])) {
        case MH_OK:
            ++r.removed;
            break;
        case MH_ERROR_NOT_CREATED:
            ++r.alreadyGone;
            break;
        default:
            ++r.failed;
            AcquireSRWLockExclusive(&gLock); // keep it for the retry pass
            PushUnique(local[i]);
            ReleaseSRWLockExclusive(&gLock);
            break;
        }
    }
    return r;
}

int hooks::LiveCount() {
    AcquireSRWLockExclusive(&gLock);
    const int n = gCount;
    ReleaseSRWLockExclusive(&gLock);
    return n;
}