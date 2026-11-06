#include "src/visuals/esp/SoundEspCore.hpp"
#include <cstdio>
#include <stdexcept>
#include <limits>
void Check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
int main() {
    using namespace sound_esp;
    try {
        Check(Audible({0,0,0},{3,4,0},5),"Distance boundary included");
        Check(!Audible({0,0,6},{0,0,0},5),"Eye height contributes to hearing distance");
        Check(!Audible({0,0,0},{1,1,1},0),"Invalid radius ignored");
        Check(!Audible({0,0,0},{std::numeric_limits<float>::infinity(),0,0},10),"Non-finite origin ignored");
        Check(Enemy(2,3,false)&&!Enemy(2,2,false)&&Enemy(2,2,true)&&!Enemy(1,3,true),"Team rules including deathmatch override");
        Check(Radius(0)==2&&Radius(1.2f)==22,"Ring grows 2 to 22 units");
        Check(Opacity(.9f)==1&&std::abs(Opacity(1.1f)-.5f)<.001f&&Opacity(1.2f)==0,"Final 0.2 second fade");
        Buffer buffer;
        buffer.Add({{0,0,0},100,true});buffer.Add({{1,0,0},500,false});buffer.Add({{2,0,0},700,true});
        buffer.Prune(1400);Check(buffer.count==2&&buffer.entries[0].time==500,"Expired entries compact without skipping");
        buffer.Clear();
        for(unsigned i=0;i<200;++i)buffer.Add({{float(i),0,0},1000+i,true});
        Check(buffer.count==128&&buffer.entries[0].origin.x==72,"Bounded storage drops oldest sounds");
        buffer.Prune(5000);Check(buffer.count==0,"All markers expire");
        std::puts("PASS: audible radius, team rules, ring growth/fade, compaction, bounds and expiry");return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"FAIL: %s\n",e.what());return 1;}
}
