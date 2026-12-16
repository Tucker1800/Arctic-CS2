#pragma once
#include "src/aim/AimCore.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace trigger_core {

// ---------------------------------------------------------------------------
// Ray/sphere test.
//
// Returns the squared perpendicular distance from `ray` to `center` in `out`
// and reports whether the centre is in front. Split out so callers can reuse
// the distance for a dead-centre fast path instead of recomputing it.
// `ray` need not be normalised: |d x r|^2 / |r|^2 cancels the |r|^2 term.
// ---------------------------------------------------------------------------
inline bool PerpDistSq(aim_core::Vec3 eye, aim_core::Vec3 ray,
                       aim_core::Vec3 center, double& out) {
    if (!aim_core::Finite(eye) || !aim_core::Finite(ray) || !aim_core::Finite(center))
        return false;
    const double dx = double(center.x) - eye.x, dy = double(center.y) - eye.y,
                 dz = double(center.z) - eye.z;
    const double rx = ray.x, ry = ray.y, rz = ray.z;
    const double norm = rx*rx + ry*ry + rz*rz;
    const double dot  = dx*rx + dy*ry + dz*rz;
    if (norm <= 0. || dot <= 0.) return false;          // zero ray, or centre behind
    const double x = dy*rz - dz*ry, y = dz*rx - dx*rz, z = dx*ry - dy*rx;
    out = (x*x + y*y + z*z) / norm;
    return true;
}

inline bool RayHitsSphere(aim_core::Vec3 eye, aim_core::Vec3 ray,
                          aim_core::Vec3 center, float radius) {
    if (!std::isfinite(radius) || radius <= 0.f) return false;
    double p;
    return PerpDistSq(eye, ray, center, p) && p <= double(radius) * radius;
}

// Cheap rejects run before the perpendicular math: drop anything whose whole
// sphere sits past `maxDist`, then anything outside the view cone. Each is a
// couple of multiplies, so distant or off-centre targets cost nearly nothing
// and never reach the cross product.
inline bool RayHitsSphereCulled(aim_core::Vec3 eye, aim_core::Vec3 ray,
                                aim_core::Vec3 center, float radius,
                                float maxDist, float minCos) {
    if (!std::isfinite(radius) || radius <= 0.f) return false;
    if (!aim_core::Finite(eye) || !aim_core::Finite(ray) || !aim_core::Finite(center))
        return false;
    const double dx = double(center.x) - eye.x, dy = double(center.y) - eye.y,
                 dz = double(center.z) - eye.z;
    const double rx = ray.x, ry = ray.y, rz = ray.z;
    const double rl   = std::sqrt(rx*rx + ry*ry + rz*rz);
    const double dist = std::sqrt(dx*dx + dy*dy + dz*dz);
    if (rl <= 0.) return false;
    if (dist - radius > maxDist) return false;          // whole sphere beyond range
    if (dist > radius) {                                // eye outside: cone test
        const double cosA = (dx*rx + dy*ry + dz*rz) / (dist * rl);
        if (cosA < minCos) return false;
    }
    return RayHitsSphere(eye, ray, center, radius);
}

// ---------------------------------------------------------------------------
// Responsiveness helpers.
// ---------------------------------------------------------------------------

// Keep the radius inflated for a short grace period after a hit so the
// crosshair skimming the silhouette edge does not produce one-tick fire gaps.
inline float HysteresisRadius(float radius, float msSinceLastHit,
                              float graceMs, float grow) {
    if (graceMs <= 0.f || msSinceLastHit > graceMs) return radius;
    const float t = 1.f - msSinceLastHit / graceMs;     // 1 at the moment of the hit
    return radius * (1.f + grow * t);
}

// Test where the target will be when the shot actually registers, not where
// it is now. Feed this the projectile/shot latency, not a full tick.
inline aim_core::Vec3 Predict(aim_core::Vec3 center, aim_core::Vec3 vel, float dt) {
    return aim_core::Vec3{ float(center.x + vel.x * dt),
                           float(center.y + vel.y * dt),
                           float(center.z + vel.z * dt) };
}

inline aim_core::Vec3 Cross(aim_core::Vec3 a, aim_core::Vec3 b) {
    return { a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x };
}

// Orthonormal basis perpendicular to the ray, so the sample disc lies in the
// plane the ray actually faces. Offsetting the centre in world X/Y alone
// mis-estimates chance for any ray that is not axis aligned.
inline void Basis(aim_core::Vec3 ray, aim_core::Vec3& u, aim_core::Vec3& v) {
    const double l = std::sqrt(double(ray.x)*ray.x + double(ray.y)*ray.y +
                               double(ray.z)*ray.z);
    const aim_core::Vec3 n{ float(ray.x/l), float(ray.y/l), float(ray.z/l) };
    const aim_core::Vec3 a =
        std::abs(n.x) < std::abs(n.y)
            ? (std::abs(n.x) < std::abs(n.z) ? aim_core::Vec3{1,0,0} : aim_core::Vec3{0,0,1})
            : (std::abs(n.y) < std::abs(n.z) ? aim_core::Vec3{0,1,0} : aim_core::Vec3{0,0,1});
    const aim_core::Vec3 c = Cross(a, n);
    const double cl = std::sqrt(double(c.x)*c.x + double(c.y)*c.y + double(c.z)*c.z);
    u = { float(c.x/cl), float(c.y/cl), float(c.z/cl) };
    v = Cross(n, u);
}

// ---------------------------------------------------------------------------
// Chance estimate from the supplied accuracy penalty, not the full weapon
// spread model. Do not invent a minimum penalty for an accurate weapon.
//
// The disc is a golden-angle sunflower mapped for uniform area; it is built
// once, so the hot path only multiplies (no per-sample sin/cos).
// `stopAt` aborts as soon as the score can no longer cross it either way.
// ---------------------------------------------------------------------------
inline constexpr int kChanceSamples = 64;

namespace detail {
struct Disc {
    std::array<float, kChanceSamples> x, y;
    Disc() {
        for (int i = 0; i < kChanceSamples; ++i) {
            const float r = std::sqrt((i + 0.5f) / kChanceSamples);
            const float a = 2.39996323f * i;
            x[i] = r * std::cos(a);
            y[i] = r * std::sin(a);
        }
    }
};
inline const Disc& disc() { static const Disc d; return d; }
}

template<class Hits>
float EstimatedChance(float penalty, Hits hits, float stopAt = 100.f) {
    if (!std::isfinite(penalty) || penalty < 0.f) return 0.f;
    if (penalty == 0.f) return hits(0.f, 0.f) ? 100.f : 0.f;
    const auto& d = detail::disc();
    int count = 0;
    for (int i = 0; i < kChanceSamples; ++i) {
        if (hits(penalty * d.x[i], penalty * d.y[i])) ++count;
        const float lo = count * 100.f / kChanceSamples;
        const float hi = lo + (kChanceSamples - i - 1) * 100.f / kChanceSamples;
        if (lo >= stopAt || hi < stopAt) return lo >= stopAt ? lo : hi;  // decided
    }
    return count * 100.f / kChanceSamples;
}

// ---------------------------------------------------------------------------
// Single-target fire decision.
// ---------------------------------------------------------------------------
inline bool ShouldFire(aim_core::Vec3 eye, aim_core::Vec3 ray,
                       aim_core::Vec3 center, float radius, float penalty,
                       float minChance) {
    if (!std::isfinite(radius) || radius <= 0.f) return false;
    double p;
    if (!PerpDistSq(eye, ray, center, p)) return false;
    if (p > double(radius) * radius) return false;
    const double core = double(radius) * 0.4;
    if (p <= core * core) return true;                  // dead centre, no sampling

    aim_core::Vec3 u, v;
    Basis(ray, u, v);
    return EstimatedChance(penalty, [&](float ox, float oy) {
        const aim_core::Vec3 c{ center.x + u.x*ox + v.x*oy,
                                center.y + u.y*ox + v.y*oy,
                                center.z + u.z*ox + v.z*oy };
        return RayHitsSphere(eye, ray, c, radius);
    }, minChance) >= minChance;
}

} // namespace trigger_core