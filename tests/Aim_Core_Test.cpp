#include "src/aim/AimCore.hpp"
#include <cassert>
#include <cstdio>
#include <limits>
int main(){
 using namespace aim_core;
 Angles target;
 assert(LookAt({0,0,64},{100,0,64},target));assert(std::abs(target.pitch)<.001f && std::abs(target.yaw)<.001f);
 assert(LookAt({0,0,64},{0,100,164},target));assert(std::abs(target.pitch+45)<.001f && std::abs(target.yaw-90)<.001f);
 assert(!LookAt({0,0,0},{0,0,0},target));assert(!LookAt({NAN,0,0},{1,2,3},target));
 assert(std::abs(Error({0,179},{0,-179})-2)<.001f);
 auto next=Smooth({0,179},{10,-179},5,1.f/60);assert(next.pitch>0 && next.pitch<10 && next.yaw>179);
 assert(std::abs(Smooth({0,0},{10,90},1,1.f/60).yaw-90)<.001f);
 const auto eased=HumanisedSmooth({0,179},{10,-179},5,1.f/60,100);
 assert(eased.pitch>0 && eased.pitch<next.pitch && eased.yaw>179);
 assert(HumanisedSmooth({0,179},{10,-179},5,1.f/60,0).pitch==next.pitch);
 assert(HumanisedSmooth({0,0},{0,0},5,1.f/60,100).yaw==0);
 const auto horizontal=CompensateRecoil({10,20},{2,3},50,0);
 const auto vertical=CompensateRecoil({10,20},{2,3},0,100);
 assert(horizontal.pitch==10 && horizontal.yaw==17);
 assert(vertical.pitch==6 && vertical.yaw==20);
 auto at60=Angles{},at120=Angles{};
 for(int i=0;i<60;++i)at60=Smooth(at60,{30,120},8,1.f/60);
 for(int i=0;i<120;++i)at120=Smooth(at120,{30,120},8,1.f/120);
 assert(std::abs(at60.yaw-at120.yaw)<.001f);
 assert(!TeamAllowed(false,false,true,2,3));assert(TeamAllowed(true,false,false,2,3));
 assert(!TeamAllowed(true,false,false,2,2));assert(TeamAllowed(true,false,true,2,2));
 assert(!TeamAllowed(true,true,true,2,2));assert(!TeamAllowed(true,false,true,0,3));
 Selection closest(10);
 assert(closest.Consider(1,6));assert(closest.Consider(2,2));assert(!closest.Consider(3,4));assert(closest.chosen==2);
 Selection locked(10,1);
 assert(locked.Consider(2,2));assert(locked.Consider(1,8));assert(!locked.Consider(3,1));assert(locked.chosen==1);
 Selection lostLock(10,1);
 assert(!lostLock.Consider(1,12));assert(lostLock.Consider(2,3));assert(lostLock.chosen==2);
 assert(!lostLock.Consider(3,NAN));assert(!lostLock.Consider(0,1));
 Gate gate;
 assert(!gate.Active(true,false,0));assert(gate.Active(true,true,0));assert(!gate.Active(true,false,0));
 assert(gate.Active(true,true,1));assert(gate.Active(true,true,1));assert(gate.Active(true,false,1));
 assert(!gate.Active(true,true,1));assert(!gate.Active(false,true,1));assert(!gate.Active(true,true,1));
 assert(!gate.Active(true,false,1));assert(gate.Active(true,true,1));
 assert(!gate.Ready(7,1000,100));assert(!gate.Ready(7,1099,100));assert(gate.Ready(7,1100,100));
 assert(!gate.Ready(8,1101,100));assert(!gate.Ready(0,1500,100));
 assert(gate.Ready(9,1500,0));assert(!gate.Ready(9,1400,100));
 gate.Reset();assert(!gate.latched && !gate.target);
 std::puts("PASS: aim angle math, wraparound, frame-rate-independent smoothing, filters, hold/toggle and reaction delay");
}
