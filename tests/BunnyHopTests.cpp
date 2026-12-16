#include <cassert>
#include <cmath>
#include "src/movement/BunnyHopTick.hpp"
#include "src/movement/StrafeSolver.hpp"

namespace {
bool near(float a, float b, float eps = 2e-3f) { return std::fabs(a - b) <= eps; }
}

int main() {
    using namespace bunny_hop;

    // Legacy surface stays intact for the frame-movement path.
    assert(HeldJumpAction(false, true) == Action::None);
    assert(HeldJumpAction(true, true) == Action::None);
    assert(HeldJumpAction(false, false) == Action::Release);
    assert(HeldJumpAction(true, false) == Action::Press);

    TickGate gate;
    assert(gate.Sample(1, 2, 3, 10, true) == Action::Press);
    assert(gate.Sample(1, 2, 3, 10, true) == Action::None);
    assert(gate.Sample(1, 2, 3, 10, false) == Action::Release);
    assert(gate.Sample(1, 2, 4, 10, true) == Action::Press);

    // Jump machine: press on the ground, hold through the takeoff command,
    // release once genuinely airborne, press again on landing.
    JumpMachine jump;
    assert(jump.Update(false, false));
    assert(!jump.edge().value && !jump.edge().released);
    assert(jump.Update(true, true));
    auto edge = jump.edge();
    assert(edge.value && edge.pressed && !edge.released);
    assert(!jump.Update(true, true));                 // held on ground, no rewrite
    assert(jump.Update(true, false));                 // takeoff grace keeps the press
    edge = jump.edge();
    assert(edge.value && !edge.pressed && !edge.released);
    assert(jump.Update(true, false));                 // second airborne tick releases
    edge = jump.edge();
    assert(!edge.value && !edge.pressed && edge.released);
    assert(!jump.Update(true, false));                // stays released
    assert(jump.Update(true, true));                  // landing presses again
    edge = jump.edge();
    assert(edge.value && edge.pressed);
    assert(jump.Update(false, true));                 // key up clears
    edge = jump.edge();
    assert(!edge.value && !edge.released);
    jump.Reset();
    assert(!jump.owns());

    using namespace strafe_solver;

    // 400 u/s, 250 wish speed at 64 Hz: the wish must sit just past
    // perpendicular so the projection lands on cap - impulse.
    const float budget = 12.f * (1.f / 64.f) * 250.f;
    const float cosine = (air_cap - budget) / 400.f;
    Vec2 out{};
    assert(axes({ 400.f, 0.f }, 0.f, budget, 1, out));
    assert(near(out.x, cosine));
    assert(near(out.x, -0.0422f) && near(out.y, 0.9991f));
    assert(axes({ 400.f, 0.f }, 0.f, budget, -1, out));
    assert(near(out.x, cosine) && near(out.y, -0.9991f));
    // The old cap * 0.5 projection would have produced this instead.
    assert(!near(out.x, air_cap * 0.5f / 400.f));

    // Too slow to matter: aim along the view.
    assert(axes({ 5.f, 0.f }, 90.f, budget, 1, out));
    assert(near(out.x, 1.f) && near(out.y, 0.f));

    // Yaw is applied: a wish 90 degrees left of a yaw-90 view is pure forward.
    assert(axes({ 0.f, 400.f }, 90.f, budget, 1, out));
    assert(near(out.x, cosine) && near(out.y, 0.9991f));

    assert(choose_side({ 1.f, 0.f }, 0.f, 0, 0) == 1);    // aligned, no history
    assert(choose_side({ 1.f, 0.f }, 90.f, 0, 0) == 1);   // velocity right of view
    assert(choose_side({ 0.f, 1.f }, 0.f, 0, 0) == -1);   // velocity left of view
    assert(choose_side({ 1.f, 0.f }, 90.f, -1, 1) == -1); // held key wins
    assert(choose_side({ 1.f, 0.f }, 0.f, 0, -1) == -1);  // dead band keeps history
    return 0;
}