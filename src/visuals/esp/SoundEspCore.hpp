#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace sound_esp {
struct Position {float x,y,z;};
struct Marker {Position origin;std::uint64_t time;bool enemy;};
inline bool Finite(Position p) {return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
inline bool Audible(Position eye,Position origin,float radius) {
    if(!Finite(eye)||!Finite(origin)||!std::isfinite(radius)||radius<=0.f||radius>32768.f)return false;
    const double x=double(eye.x)-origin.x,y=double(eye.y)-origin.y,z=double(eye.z)-origin.z;
    return x*x+y*y+z*z<=double(radius)*radius;
}
inline bool Enemy(int localTeam,int team,bool teammatesEnemies) {
    return localTeam>1&&localTeam<=3&&team>1&&team<=3&&(teammatesEnemies||localTeam!=team);
}
inline float Radius(float age) {return 2.f+std::clamp(age/1.2f,0.f,1.f)*20.f;}
inline float Opacity(float age) {return std::clamp((1.2f-age)/.2f,0.f,1.f);}
struct Buffer {
    static constexpr unsigned Capacity=128;
    std::array<Marker,Capacity> entries{};
    unsigned count=0;
    void Clear(){count=0;}
    void Prune(std::uint64_t now) {
        unsigned kept=0;
        for(unsigned i=0;i<count;++i)
            if(now>=entries[i].time&&now-entries[i].time<1200)entries[kept++]=entries[i];
        count=kept;
    }
    void Add(Marker marker) {
        Prune(marker.time);
        if(count==Capacity) {std::move(entries.begin()+1,entries.end(),entries.begin());--count;}
        entries[count++]=marker;
    }
};
}
