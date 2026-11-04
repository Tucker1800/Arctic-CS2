#include "src/movement/BunnyHopTick.hpp"
#include <cassert>
#include <iostream>

int main() {
    using namespace bunny_hop;
    TickGate gate;
    assert(gate.Sample(1,2,99,100,true) == Action::Press);
    // Repeated observations of the same command do not duplicate presses.
    assert(gate.Sample(1,2,99,100,true) == Action::None);
    assert(gate.Sample(1,2,99,101,false) == Action::Release);
    assert(gate.Sample(1,2,99,101,false) == Action::None);
    assert(gate.Sample(1,2,99,102,true) == Action::Press);
    assert(gate.Sample(1,2,100,102,true) == Action::Press); // New command in same tick.
    // Respawn, reconnect and tick rollback all start independent samples.
    assert(gate.Sample(3,2,99,102,true) == Action::Press);
    assert(gate.Sample(3,4,99,102,false) == Action::Release);
    assert(gate.Sample(3,4,99,0,true) == Action::Press);
    gate.Reset();
    assert(gate.Sample(3,4,99,0,true) == Action::Press);
    assert(gate.Sample(0,4,99,1,true) == Action::None);
    assert(gate.Sample(3,0,99,1,true) == Action::None);
    assert(gate.Sample(3,4,99,-1,true) == Action::None);
    assert(gate.Sample(3,4,99,1,false) == Action::Release);
    std::cout << "Bunny-hop tick checks passed\n";
}
