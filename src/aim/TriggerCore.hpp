#pragma once
#include "src/aim/AimCore.hpp"
#include <cmath>

namespace trigger_core {
// Avoid subtracting two large squared distances when testing a small head at
// long range. The cross product measures perpendicular distance directly.
// `ray` need not be normalised: |d x r|^2 / |r|^2 is the perpendicular
// distance squared, so the |r|^2 term on the right cancels it exactly.
inline bool RayHitsSphere(aim_core::Vec3 eye, aim_core::Vec3 ray,
                          aim_core::Vec3 center, float radius) {
    if (!aim_core::Finite(eye) || !aim_core::Finite(ray) || !aim_core::Finite(center) ||
        !std::isfinite(radius) || radius <= 0.f) return false;
    const double dx=double(center.x)-eye.x, dy=double(center.y)-eye.y, dz=double(center.z)-eye.z;
    const double rx=ray.x, ry=ray.y, rz=ray.z;
    const double norm=rx*rx+ry*ry+rz*rz;
    if (norm <= 0. || dx*rx+dy*ry+dz*rz <= 0.) return false;
    const double x=dy*rz-dz*ry, y=dz*rx-dx*rz, z=dx*ry-dy*rx;
    return x*x+y*y+z*z <= double(radius)*radius*norm;
}

// An estimate from the supplied accuracy penalty, not the full weapon spread
// model. In particular, do not invent a minimum penalty for an accurate weapon.
template<class Hits>
float EstimatedChance(float penalty, Hits hits) {
    if (!std::isfinite(penalty) || penalty < 0.f) return 0.f;
    if (penalty == 0.f) return hits(0.f,0.f) ? 100.f : 0.f;
    constexpr int samples=64;
    int count=0;
    for (int i=0; i<samples; ++i) {
        const float radius=penalty*std::sqrt((i+.5f)/samples);
        const float angle=2.39996323f*i;
        if (hits(radius*std::cos(angle),radius*std::sin(angle))) ++count;
    }
    return count*100.f/samples;
}
}
