#pragma once
#include "grenade_prediction.h"
#include <algorithm>

namespace arctic::grenades {
// Recorded samples, not predicted positions. Discontinuities start a new trail.
struct GrenadeTrail {
    std::vector<Vec3> points;
    uint64_t sampled=0,moved=0;
    void Observe(Vec3 position,uint64_t now) {
        if(!position.finite() || std::abs(position.x)>200000 || std::abs(position.y)>200000 || std::abs(position.z)>200000)return;
        if(!points.empty() && (now<sampled || now-sampled>250 || (position-points.back()).length_sq()>256*256))points.clear();
        if(!points.empty() && now-sampled<15)return;
        sampled=now;
        if(!points.empty() && (position-points.back()).length_sq()<.25f)return;
        moved=now;
        if(points.size()==512)points.erase(points.begin());
        points.push_back(position);
    }
    float Opacity(uint64_t now) const {
        if(points.empty() || now<moved)return 0;
        return std::clamp(1.f-(float(now-moved)-500.f)/2500.f,0.f,1.f);
    }
};
}
