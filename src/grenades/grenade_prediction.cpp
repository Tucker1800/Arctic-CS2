#include "grenade_prediction.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace arctic::grenades {
namespace {
constexpr float kStopSpeedSq = 2036.0f;
constexpr float kMolotovSlopeZ = 0.8660254f;
constexpr float kSteepNormalZ = 0.7f;
constexpr float kSteepSpeedSq = 96000.0f;
constexpr float kEpsilon = 1.0e-5f;
constexpr int kPointStride = 4;
constexpr int kMaxBounces = 20;
constexpr float kPi = 3.14159265358979323846f;

Vec3 Cross(Vec3 a, Vec3 b) {
    return {a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x};
}

bool Finite(const Angles& a) {
    return std::isfinite(a.pitch) && std::isfinite(a.yaw) && std::isfinite(a.roll);
}

bool ValidTrace(const TraceResult& t) {
    return std::isfinite(t.fraction) && t.fraction >= 0.0f && t.fraction <= 1.0f
        && t.end_pos.finite() && t.normal.finite();
}

TraceResult NormaliseTrace(TraceResult t, Vec3 end) {
    if (!t.hit) { t.fraction = 1.0f; t.end_pos = end; t.normal = {}; }
    return t;
}

bool Molotov(GrenadeKind k) {
    return k == GrenadeKind::Molotov || k == GrenadeKind::Incendiary;
}

bool ShouldDetonate(GrenadeKind kind, Vec3 vel, int tick) {
    switch (kind) {
    case GrenadeKind::Smoke:
    case GrenadeKind::Decoy: {
        const float horizontal = std::sqrt(vel.x*vel.x + vel.y*vel.y);
        const float threshold = kind == GrenadeKind::Smoke ? 0.1f : 0.2f;
        return horizontal < threshold && (tick % 12) == 0;
    }
    case GrenadeKind::HE:
    case GrenadeKind::Flashbang:
        return (tick - 8) * kSimDt > 1.5f;
    case GrenadeKind::Molotov:
    case GrenadeKind::Incendiary:
        return tick * kSimDt > 2.0f; // approximate failsafe; impact is the normal route
    }
    return false;
}

void AppendTail(Trajectory& t) {
    if (t.points.empty() || (t.points.back() - t.end_pos).length_sq() > 1.0f)
        t.points.push_back(t.end_pos);
}

} // namespace

std::optional<GrenadeKind> FromDefinitionIndex(uint16_t id) {
    switch (id) {
    case 43: return GrenadeKind::Flashbang;
    case 44: return GrenadeKind::HE;
    case 45: return GrenadeKind::Smoke;
    case 46: return GrenadeKind::Molotov;
    case 47: return GrenadeKind::Decoy;
    case 48: return GrenadeKind::Incendiary;
    default: return std::nullopt;
    }
}

float DefaultThrowSpeed(GrenadeKind kind) { return Molotov(kind) ? 700.0f : 750.0f; }

Vec3 ForwardFromAngles(Angles angles) {
    if (!Finite(angles)) return {};
    const float p = angles.pitch * kPi / 180.0f;
    const float y = angles.yaw * kPi / 180.0f;
    return {std::cos(p)*std::cos(y), std::cos(p)*std::sin(y), -std::sin(p)};
}

Vec3 ComputeInitialVelocity(Angles angles, float base_velocity, float strength,
                            Vec3 inherited_player_velocity) {
    if (!Finite(angles) || !std::isfinite(base_velocity) || !std::isfinite(strength)
        || !inherited_player_velocity.finite()) return {};
    strength = std::clamp(strength, 0.0f, 1.0f);
    if (std::abs(strength - 0.5f) < 0.1f) strength = 0.5f;
    angles.pitch -= (90.0f - std::abs(angles.pitch)) * (10.0f / 90.0f);
    const float throw_speed = (strength * 0.7f + 0.3f)
        * std::clamp(base_velocity * 0.9f, 15.0f, 750.0f);
    return ForwardFromAngles(angles)*throw_speed + inherited_player_velocity*1.25f;
}

Vec3 ClipVelocity(Vec3 v, Vec3 n, float overbounce) {
    Vec3 out = v - n * (v.dot(n)*overbounce);
    if (std::abs(out.x) < 0.1f) out.x = 0.0f;
    if (std::abs(out.y) < 0.1f) out.y = 0.0f;
    if (std::abs(out.z) < 0.1f) out.z = 0.0f;
    return out;
}

std::optional<TraceResult> TraceGrenadeHull(Vec3 start, Vec3 end,
                                           const CollisionProvider& collisions) {
    if (!start.finite() || !end.finite()) return std::nullopt;
    if (collisions.hull) {
        auto result = collisions.hull(start, end, kHullRadius);
        if (result && ValidTrace(*result)) return NormaliseTrace(*result, end);
    }
    if (!collisions.ray) return std::nullopt;
    auto center = collisions.ray(start, end);
    if (!center || !ValidTrace(*center)) return std::nullopt;
    TraceResult best = NormaliseTrace(*center, end);
    Vec3 segment = end - start;
    const float seg_length = segment.length();
    if (seg_length <= kEpsilon) return best;

    const Vec3 dir = segment * (1.0f / seg_length);
    const Vec3 helper = std::abs(dir.z) < 0.9f ? Vec3{0,0,1} : Vec3{1,0,0};
    const Vec3 raw = Cross(dir, helper);
    const float raw_len = raw.length();
    if (raw_len <= kEpsilon) return best;
    const Vec3 p1 = raw * (1.0f / raw_len);
    const Vec3 p2 = Cross(dir, p1);
    const std::array<Vec3,4> offsets = {p1*kHullRadius, p1*-kHullRadius,
                                        p2*kHullRadius, p2*-kHullRadius};
    for (const Vec3 offset : offsets) {
        auto t = collisions.ray(start + offset, end + offset);
        if (!t || !ValidTrace(*t)) return std::nullopt;
        if (t->hit && (!best.hit || t->fraction < best.fraction)) {
            best = *t;
        }
    }
    best.end_pos = start + segment * best.fraction; // centerline, not offset ray
    return best;
}

Trajectory Simulate(Vec3 start, Vec3 initial_velocity, GrenadeKind kind,
                    const CollisionProvider& collisions) {
    Trajectory t;
    t.end_pos = start;
    if (!start.finite() || !initial_velocity.finite()) return t;
    t.points.reserve(kMaxTicks / kPointStride + 32);
    if (!collisions.ray && !collisions.hull) {
        t.reason = EndReason::TraceUnavailable;
        return t;
    }
    Vec3 pos = start, vel = initial_velocity;
    int bounce_count = 0;
    for (int tick = 0; tick < kMaxTicks; ++tick) {
        if (tick % kPointStride == 0) t.points.push_back(pos);
        const float vz_new = vel.z - kGravity*kSimDt;
        const Vec3 movement{vel.x*kSimDt, vel.y*kSimDt,
                            (vel.z+vz_new)*0.5f*kSimDt};
        vel.z = vz_new;
        const auto trace = TraceGrenadeHull(pos, pos+movement, collisions);
        if (!trace) {
            t.reason = EndReason::TraceUnavailable;
            t.end_pos = pos;
            AppendTail(t);
            return t;
        }
        pos = trace->end_pos;
        bool impact_detonated = false;
        if (trace->hit) {
            ++bounce_count;
            t.bounces.push_back(pos);
            const Vec3 n = trace->normal;
            if (n.length_sq() <= kEpsilon) {
                t.reason = EndReason::TraceUnavailable;
                t.end_pos = pos;
                AppendTail(t);
                return t;
            }
            if (Molotov(kind) && (n.z >= kMolotovSlopeZ || vel.length_sq() < kStopSpeedSq)) {
                vel = {};
                impact_detonated = true;
            } else {
                Vec3 new_vel = ClipVelocity(vel, n, 2.0f)*kElasticity;
                if (n.z > kSteepNormalZ) {
                    if (new_vel.length_sq() > kSteepSpeedSq) {
                        const float speed = new_vel.length();
                        const float alignment = new_vel.dot(n) / speed;
                        if (alignment > 0.5f) new_vel = new_vel*(1.5f - alignment);
                    }
                    if (new_vel.length_sq() < kStopSpeedSq) new_vel = {};
                }
                vel = new_vel;
                const float remaining = 1.0f - trace->fraction;
                if (remaining > 0 && vel.length_sq() > kEpsilon) {
                    const auto post = TraceGrenadeHull(pos, pos+vel*(remaining*kSimDt), collisions);
                    if (!post) {
                        t.reason = EndReason::TraceUnavailable;
                        t.end_pos = pos;
                        AppendTail(t);
                        return t;
                    }
                    pos = post->end_pos;
                }
            }
        }
        t.end_pos = pos;
        if (trace->hit) t.points.push_back(pos);
        if (impact_detonated || ShouldDetonate(kind, vel, tick)) {
            t.reason = EndReason::Detonated;
            AppendTail(t);
            return t;
        }
        if (bounce_count > kMaxBounces) {
            t.reason = EndReason::BounceLimit;
            AppendTail(t);
            return t;
        }
    }
    t.reason = EndReason::TimedOut;
    AppendTail(t);
    return t;
}

} // namespace arctic::grenades
