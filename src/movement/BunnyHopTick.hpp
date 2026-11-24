#pragma once
#include <cstdint>

namespace bunny_hop {
enum class Action { None, Press, Release };
// GatherMovement runs after native input has recorded the current press edge.
// Leave that edge intact even if prediction has already marked us airborne.
inline Action HeldJumpAction(bool grounded, bool freshPress) {
    if (freshPress) return Action::None;
    return grounded ? Action::Press : Action::Release;
}
class TickGate {
    uintptr_t pawn_ = 0, clock_ = 0, command_ = 0;
    int tick_ = -1;
    Action last_ = Action::None;
public:
    void Reset() { pawn_ = clock_ = command_ = 0; tick_ = -1; last_ = Action::None; }
    // Dedupes per command, not per tick: CS2 can re-enter CreateMove for the
    // same clientTickCount, and every one of those commands needs its own
    // button write. A repeat of the same command only re-emits when the desired
    // action flips, so landing mid-tick still produces the press.
    Action Sample(uintptr_t pawn, uintptr_t clock, uintptr_t command, int tick, bool grounded) {
        if (!pawn || !clock || !command || tick < 0) { Reset(); return Action::None; }
        const Action want = grounded ? Action::Press : Action::Release;
        if (pawn == pawn_ && clock == clock_ && command == command_ && tick == tick_ && want == last_)
            return Action::None;
        pawn_ = pawn; clock_ = clock; command_ = command; tick_ = tick; last_ = want;
        return want;
    }
};
}
