#pragma once
#include <cstdint>

namespace bunny_hop {
enum class Action { None, Press, Release };

// Retained for the frame-movement path and the existing callers.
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
    Action Sample(uintptr_t pawn, uintptr_t clock, uintptr_t command, int tick, bool grounded) {
        if (!pawn || !clock || !command || tick < 0) { Reset(); return Action::None; }
        const Action want = grounded ? Action::Press : Action::Release;
        if (pawn == pawn_ && clock == clock_ && command == command_ && tick == tick_ && want == last_)
            return Action::None;
        pawn_ = pawn; clock_ = clock; command_ = command; tick_ = tick; last_ = want;
        return want;
    }
};

// Edge-accurate jump owner for the gathered-input path.
//
// The native gather has already recorded the physical press edge before the
// hook runs, so the machine owns the bit outright and derives both edges from
// the ground state rather than guessing from a "fresh press" flag.
//
// One airborne grace tick keeps the press alive through the takeoff command,
// where prediction has already cleared FL_ONGROUND but the server has not
// applied the jump yet. Without it, a landing that predicts a tick late is
// silently dropped and the hop chain ends.
class JumpMachine {
public:
    struct Edge { bool value{}; bool pressed{}; bool released{}; };

    // Returns true when the command buffer needs the jump bit rewritten.
    bool Update(bool held, bool grounded) noexcept {
        previous_ = want_;
        if (!held) {
            airborne_ = 0;
            want_ = false;
        } else {
            if (grounded) airborne_ = 0;
            else if (airborne_ < 0xFFFFu) ++airborne_;
            want_ = grounded || airborne_ <= 1u;
        }
        const bool changed = !owned_ || want_ != previous_;
        owned_ = true;
        return changed;
    }

    Edge edge() const noexcept { return { want_, want_ && !previous_, !want_ && previous_ }; }
    bool owns() const noexcept { return owned_; }
    bool value() const noexcept { return want_; }
    void Reset() noexcept { owned_ = want_ = previous_ = false; airborne_ = 0; }

private:
    bool owned_ = false, want_ = false, previous_ = false;
    unsigned airborne_ = 0;
};
} // namespace bunny_hop