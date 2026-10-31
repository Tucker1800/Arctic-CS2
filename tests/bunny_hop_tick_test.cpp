#include "BunnyHopTick.hpp"
#include <cassert>
#include <iostream>

int main() {
    using namespace bunny_hop;
    TickGate gate;
    assert(gate.Sample(1,2,100,true) == Action::Press);
    // Multiple CreateMove calls in one tick never emit duplicate presses.
    assert(gate.Sample(1,2,100,true) == Action::None);
    assert(gate.Sample(1,2,101,false) == Action::Release);
    assert(gate.Sample(1,2,101,false) == Action::None);
    assert(gate.Sample(1,2,102,true) == Action::Press);
    // Respawn, reconnect and tick rollback all start independent samples.
    assert(gate.Sample(3,2,102,true) == Action::Press);
    assert(gate.Sample(3,4,102,false) == Action::Release);
    assert(gate.Sample(3,4,0,true) == Action::Press);
    gate.Reset();
    assert(gate.Sample(3,4,0,true) == Action::Press);
    assert(gate.Sample(0,4,1,true) == Action::None);
    assert(gate.Sample(3,0,1,true) == Action::None);
    assert(gate.Sample(3,4,-1,true) == Action::None);
    assert(gate.Sample(3,4,1,false) == Action::Release);
    std::cout << "Bunny-hop tick checks passed\n";
}
