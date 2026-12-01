#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace sound_esp {
struct Position {float x,y,z;};
struct Marker {Position origin;std::uint64_t time;bool enemy;float distance;bool occluded;};

inline bool Finite(Position p) {return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}

inline float Distance(Position a, Position b) {
    const double x=double(a.x)-b.x,y=double(a.y)-b.y,z=double(a.z)-b.z;
    return float(std::sqrt(x*x+y*y+z*z));
}

// The event already carries the audible radius; a sound is only usable if the
// eye is inside it. Distance is returned for the proximity ramp.
inline bool Audible(Position eye,Position origin,float radius,float& distance) {
    if(!Finite(eye)||!Finite(origin)||!std::isfinite(radius)||radius<=0.f||radius>32768.f)return false;
    distance=Distance(eye,origin);
    return std::isfinite(distance)&&distance<=radius;
}

inline bool Enemy(int localTeam,int team,bool teammatesEnemies) {
    return localTeam>1&&localTeam<=3&&team>1&&team<=3&&(teammatesEnemies||localTeam!=team);
}

constexpr unsigned kLifeMs = 1600;

struct Buffer {
    static constexpr unsigned Capacity=128;
    std::array<Marker,Capacity> entries{};
    unsigned count=0;
    void Clear(){count=0;}
    void Prune(std::uint64_t now) {
        unsigned kept=0;
        for(unsigned i=0;i<count;++i)
            if(now>=entries[i].time&&now-entries[i].time<kLifeMs)entries[kept++]=entries[i];
        count=kept;
    }
    void Add(Marker marker) {
        Prune(marker.time);
        if(count==Capacity) {std::move(entries.begin()+1,entries.end(),entries.begin());--count;}
        entries[count++]=marker;
    }
};

// ---------------------------------------------------------------- rendering
// The core stays free of ImGui: the caller projects and draws. Colour is
// packed like IM_COL32 so it drops straight into AddCircle.
struct ScreenPoint {float x,y;bool visible;};
struct RingStyle {std::uint32_t enemy,friendly;float maxDistance;bool dimOccluded=true;};
struct Ring {float x,y,radius,thickness;std::uint32_t colour;bool dashed;};

// Shift toward hot red as the source closes in; the configured colour is the
// far end of the ramp, so enemy/friendly identity survives.
inline std::uint32_t Heat(std::uint32_t base,float t) {
    const float k=std::clamp(t,0.f,1.f);
    const auto channel=[k](std::uint32_t packed,int shift,int near) {
        const int far=int((packed>>shift)&0xFF);
        return std::uint32_t(int(near+(far-near)*k));
    };
    return channel(base,0,255)|(channel(base,8,60)<<8)|(channel(base,16,40)<<16)|((base>>24)<<24);
}

template <class Project>
unsigned BuildRings(const Buffer& buffer,std::uint64_t now,const RingStyle& style,
                    Project project,Ring* out,unsigned capacity) {
    unsigned written=0;
    for(unsigned i=0;i<buffer.count&&written<capacity;++i) {
        const Marker& marker=buffer.entries[i];
        if(now<marker.time)continue;
        const float age=float(now-marker.time);
        if(age>=float(kLifeMs))continue;
        ScreenPoint at;
        if(!project(marker.origin,at)||!at.visible)continue;
        const float t=age/float(kLifeMs);
        const float near=1.f-std::clamp(marker.distance/std::max(1.f,style.maxDistance),0.f,1.f);
        const float fade=(1.f-t)*(marker.occluded&&style.dimOccluded?0.45f:1.f);
        const std::uint32_t base=marker.enemy?style.enemy:style.friendly;
        out[written++]={at.x,at.y,
            (10.f+26.f*t)*(0.7f+0.9f*near),
            1.2f+2.4f*near*fade,
            (Heat(base,1.f-near)&0x00FFFFFFu)|
                (std::uint32_t(float(base>>24)*(0.25f+0.75f*near)*fade)<<24),
            marker.occluded&&style.dimOccluded};
    }
    return written;
}
} // namespace sound_esp
