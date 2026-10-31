#pragma once
#include <cstdint>

namespace bunny_hop {
enum class Action { None, Press, Release };
class TickGate {
    uintptr_t pawn_ = 0, clock_ = 0;
    int tick_ = -1;
public:
    void Reset() { pawn_ = clock_ = 0; tick_ = -1; }
    Action Sample(uintptr_t pawn, uintptr_t clock, int tick, bool grounded) {
        if (!pawn || !clock || tick < 0) { Reset(); return Action::None; }
        if (pawn == pawn_ && clock == clock_ && tick == tick_) return Action::None;
        pawn_ = pawn; clock_ = clock; tick_ = tick;
        return grounded ? Action::Press : Action::Release;
    }
};
}
