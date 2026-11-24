#include "src/movement/BunnyHopTick.hpp"
#include "src/movement/Movement_Policy.hpp"
#include <cassert>

int main() {
    using namespace bunny_hop;
    assert(HeldJumpAction(false,true)==Action::None); // Predicted takeoff preserves the manual edge.
    assert(HeldJumpAction(true,true)==Action::None);
    assert(HeldJumpAction(false,false)==Action::Release);
    assert(HeldJumpAction(true,false)==Action::Press);
    TickGate gate;
    assert(gate.Sample(1,2,3,10,true)==Action::Press);
    assert(gate.Sample(1,2,3,10,true)==Action::None);
    assert(gate.Sample(1,2,3,10,false)==Action::Release);
    assert(gate.Sample(1,2,4,10,true)==Action::Press);

    using namespace movement_policy;
    Input in{};
    in.valid=true;in.commandNumber=1;in.buttons=Jump;in.velocity.z=-100;
    in.traceValid=true;in.gravity=800;in.gravityScale=1;in.standableNormal=.7f;
    in.mins={-16,-16,0};in.maxs={16,16,72};
    Options options{};options.bhop=true;
    DirectionState directions;
    int traces=0;
    Trace hit{.5f,{0,0,1},{0,0,0}};
    auto trace=[&](Vec3 start,Vec3 end,Vec3 mins,Vec3 maxs)->std::optional<Trace> {
        ++traces;
        assert(end.z<start.z && mins.z==0 && maxs.z==72);
        if(in.buttons&Duck)assert(start.z==-9.f);
        return hit;
    };
    auto plan=Build(in,options,directions,trace);
    assert(traces==1 && (plan.clearButtons&Jump) && plan.count==2);
    assert(!plan.steps[0].pressed && plan.steps[0].when==31.f/64.f);
    assert(plan.steps[1].pressed && plan.steps[1].when==32.f/64.f);
    assert(plan.steps[0].button==Jump && plan.steps[1].button==Jump);
    in.buttons|=Duck;in.duckAmount=1;in.maxs.z=54;
    assert(Build(in,options,directions,trace).count==2);
    in.buttons=Jump;in.duckAmount=0;in.maxs.z=72;
    hit.normal={.6f,0,.6f}; // A steep surface cannot schedule a landing jump.
    assert(Build(in,options,directions,trace).count==0);
    hit.normal={0,0,1};hit.fraction=1;
    assert(Build(in,options,directions,trace).count==0);
    hit.fraction=.001f;
    plan=Build(in,options,directions,trace);
    assert(plan.count==1 && plan.steps[0].when==1.f/64.f);
    in.jumpPressed=true;traces=0;
    plan=Build(in,options,directions,trace);
    assert(!plan.Changed() && traces==0);
    in.jumpPressed=false;in.autoBunnyhop=true;
    assert(!Build(in,options,directions,trace).Changed() && traces==0);
    in.autoBunnyhop=false;in.moveType=9;
    assert(!Build(in,options,directions,trace).Changed());
    in.moveType=7;
    assert(!Build(in,options,directions,trace).Changed());
}
