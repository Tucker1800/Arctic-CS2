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
constexpr int kPointStride = 1;
constexpr int kMaxBounces = 20;
constexpr float kPi = 3.14159265358979323846f;

Vec3 Cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

bool Finite(const Angles& a) {
    return std::isfinite(a.pitch) && std::isfinite(a.yaw) && std::isfinite(a.roll);
}

bool ValidTrace(const TraceResult& t) {
    return std::isfinite(t.fraction) && t.fraction >= 0.0f && t.fraction <= 1.0f && t.end_pos.finite() &&
           t.normal.finite() && (!t.hit || (t.normal.length_sq() > 0.99f && t.normal.length_sq() < 1.01f));
}

TraceResult NormaliseTrace(TraceResult t, Vec3 end) {
    if (!t.hit) {
        t.fraction = 1.0f;
        t.end_pos = end;
        t.normal = {};
    }
    return t;
}

bool Molotov(GrenadeKind k) {
    return k == GrenadeKind::Molotov || k == GrenadeKind::Incendiary;
}

bool ShouldDetonate(GrenadeKind kind, Vec3 vel, int tick) {
    switch (kind) {
    case GrenadeKind::Smoke:
    case GrenadeKind::Decoy: {
        const float horizontal = std::sqrt(vel.x * vel.x + vel.y * vel.y);
        const float threshold = kind == GrenadeKind::Smoke ? 0.1f : 0.2f;
        return tick >= 12 && horizontal < threshold && (tick % 12) == 0;
    }
    case GrenadeKind::HE:
    case GrenadeKind::Flashbang:
        return (tick - 8) * kSimDt > 1.5f;
    case GrenadeKind::Molotov:
    case GrenadeKind::Incendiary:
        // Sloped walls bounce; a standable fire surface detonates at contact.
        // Vesta uses the ordinary two-second fire-grenade fuse in flight.
        return tick * kSimDt > 2.0f;
    }
    return false;
}

void AppendTail(Trajectory& t) {
    if (t.points.empty() || (t.points.back() - t.end_pos).length_sq() > 1.0f)
        t.points.push_back(t.end_pos);
}

} // namespace

std::optional<CameraPose> CameraFromViewProjection(const float* m, Vec3 playerOrigin) {
    if (!m || !playerOrigin.finite())
        return std::nullopt;
    for (int i = 0; i < 16; ++i)
        if (!std::isfinite(m[i]))
            return std::nullopt;
    const Vec3 a{m[0], m[1], m[2]}, b{m[4], m[5], m[6]}, c{m[12], m[13], m[14]};
    const Vec3 bc = Cross(b, c), ca = Cross(c, a), ab = Cross(a, b);
    const float determinant = a.dot(bc), length = c.length();
    if (std::abs(determinant) < 1.e-6f || length < 0.1f)
        return std::nullopt;
    const Vec3 eye = (bc * (-m[3]) + ca * (-m[7]) + ab * (-m[15])) * (1.0f / determinant);
    const Vec3 offset = eye - playerOrigin;
    if (!eye.finite() || offset.x * offset.x + offset.y * offset.y > 32.0f * 32.0f || offset.z < 16 || offset.z > 100)
        return std::nullopt; // third-person/spectator cameras are not throw origins
    const Vec3 forward = c * (1.0f / length);
    CameraPose pose{eye, forward, {}};
    pose.angles.pitch = std::atan2(-forward.z, std::sqrt(forward.x * forward.x + forward.y * forward.y)) * 180.0f / kPi;
    pose.angles.yaw = std::atan2(forward.y, forward.x) * 180.0f / kPi;
    return pose;
}

std::optional<GrenadeKind> FromDefinitionIndex(uint16_t id) {
    switch (id) {
    case 43:
        return GrenadeKind::Flashbang;
    case 44:
        return GrenadeKind::HE;
    case 45:
        return GrenadeKind::Smoke;
    case 46:
        return GrenadeKind::Molotov;
    case 47:
        return GrenadeKind::Decoy;
    case 48:
        return GrenadeKind::Incendiary;
    default:
        return std::nullopt;
    }
}

float DefaultThrowSpeed(GrenadeKind kind) {
    return Molotov(kind) ? 700.0f : 750.0f;
}

float PreviewRadius(GrenadeKind kind) {
    switch (kind) {
    case GrenadeKind::HE:
        return 350.0f;
    case GrenadeKind::Smoke:
        return 144.0f;
    case GrenadeKind::Molotov:
        return 180.0f;
    case GrenadeKind::Incendiary:
        return 150.0f;
    default:
        return 0.0f; // flash/decoy have no useful fixed circular effect boundary
    }
}
const char* RadiusLabel(GrenadeKind kind) {
    switch (kind) {
    case GrenadeKind::HE:
        return "approx HE range: 350u (not guaranteed damage)";
    case GrenadeKind::Smoke:
        return "approx smoke footprint: 144u";
    case GrenadeKind::Molotov:
        return "approx fire footprint: 180u";
    case GrenadeKind::Incendiary:
        return "approx fire footprint: 150u";
    default:
        return "no fixed effect radius";
    }
}

Vec3 ForwardFromAngles(Angles angles) {
    if (!Finite(angles))
        return {};
    const float p = angles.pitch * kPi / 180.0f;
    const float y = angles.yaw * kPi / 180.0f;
    return {std::cos(p) * std::cos(y), std::cos(p) * std::sin(y), -std::sin(p)};
}

Vec3 ComputeInitialVelocity(Angles angles, float base_velocity, float strength, Vec3 inherited_player_velocity) {
    if (!Finite(angles) || !std::isfinite(base_velocity) || !std::isfinite(strength) ||
        !inherited_player_velocity.finite())
        return {};
    strength = std::clamp(strength, 0.0f, 1.0f);
    if (std::abs(strength - 0.5f) < 0.1f)
        strength = 0.5f;
    angles.pitch = std::remainder(angles.pitch, 360.f);
    if (angles.pitch > 90.f)
        angles.pitch -= 360.f;
    else if (angles.pitch < -90.f)
        angles.pitch += 360.f;
    angles.pitch = std::clamp(angles.pitch, -90.f, 90.f);
    angles.pitch -= (90.0f - std::abs(angles.pitch)) * (10.0f / 90.0f);
    const float throw_speed = (strength * 0.7f + 0.3f) * std::clamp(base_velocity * 0.9f, 15.0f, 750.0f);
    return ForwardFromAngles(angles) * throw_speed + inherited_player_velocity * 1.25f;
}

Vec3 ClipVelocity(Vec3 v, Vec3 n, float overbounce) {
    Vec3 out = v - n * (v.dot(n) * overbounce);
    if (std::abs(out.x) < 0.1f)
        out.x = 0.0f;
    if (std::abs(out.y) < 0.1f)
        out.y = 0.0f;
    if (std::abs(out.z) < 0.1f)
        out.z = 0.0f;
    return out;
}

std::optional<ThrowLaunch> PrepareThrow(Vec3 eye, Angles angles, float base_velocity, float strength,
                                        Vec3 player_velocity, const CollisionProvider& collisions) {
    if (!eye.finite() || !Finite(angles) || !std::isfinite(base_velocity) || base_velocity <= 0 ||
        !std::isfinite(strength) || !player_velocity.finite())
        return std::nullopt;
    strength = std::clamp(strength, 0.f, 1.f);
    if (std::abs(strength - .5f) < .1f)
        strength = .5f;
    // The same adjusted pitch drives launch direction and initial velocity.
    const Vec3 direction = ComputeInitialVelocity(angles, base_velocity, 1.f, {});
    const float speed = direction.length();
    if (speed <= 0)
        return std::nullopt;
    const Vec3 forward = direction * (1.f / speed);
    eye.z += strength * 12.f - 12.f;
    const auto clearance = TraceGrenadeHull(eye, eye + forward * 22.f, collisions);
    if (!clearance)
        return std::nullopt;
    return ThrowLaunch{clearance->end_pos - forward * 6.f,
                       ComputeInitialVelocity(angles, base_velocity, strength, player_velocity)};
}

std::optional<TraceResult> TraceGrenadeHull(Vec3 start, Vec3 end, const CollisionProvider& collisions) {
    if (!start.finite() || !end.finite())
        return std::nullopt;
    if (collisions.hull) {
        auto result = collisions.hull(start, end, kHullRadius);
        if (result && ValidTrace(*result))
            return NormaliseTrace(*result, end);
        return std::nullopt;
    }
    if (!collisions.ray)
        return std::nullopt;
    auto center = collisions.ray(start, end);
    if (!center || !ValidTrace(*center))
        return std::nullopt;
    TraceResult best = NormaliseTrace(*center, end);
    Vec3 segment = end - start;
    const float seg_length = segment.length();
    if (seg_length <= kEpsilon)
        return best;

    const Vec3 dir = segment * (1.0f / seg_length);
    const Vec3 helper = std::abs(dir.z) < 0.9f ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
    const Vec3 raw = Cross(dir, helper);
    const float raw_len = raw.length();
    if (raw_len <= kEpsilon)
        return best;
    const Vec3 p1 = raw * (1.0f / raw_len);
    const Vec3 p2 = Cross(dir, p1);
    const std::array<Vec3, 4> offsets = {p1 * kHullRadius, p1 * -kHullRadius, p2 * kHullRadius, p2 * -kHullRadius};
    for (const Vec3 offset : offsets) {
        auto t = collisions.ray(start + offset, end + offset);
        // A grazing offset ray leaving the mesh must not discard the whole
        // trace; three of four offsets still bound the hull.
        if (!t || !ValidTrace(*t))
            continue;
        if (t->hit && (!best.hit || t->fraction < best.fraction)) {
            best = *t;
        }
    }
    best.end_pos = start + segment * best.fraction; // centerline, not offset ray
    return best;
}

Trajectory Simulate(Vec3 start, Vec3 initial_velocity, GrenadeKind kind, const CollisionProvider& collisions) {
    Trajectory t;
    t.end_pos = start;
    if (!start.finite() || !initial_velocity.finite())
        return t;
    t.points.reserve(kMaxTicks / kPointStride + 32);
    if (!collisions.ray && !collisions.hull) {
        t.reason = EndReason::TraceUnavailable;
        return t;
    }
    Vec3 pos = start, vel = initial_velocity;
    int bounce_count = 0;
    bool resting = false;
    for (int tick = 0; tick < kMaxTicks; ++tick) {
        t.duration = tick * kSimDt;
        if (tick % kPointStride == 0)
            t.points.push_back(pos);
        bool impact_detonated = false, hitThisTick = false;
        float remaining = kSimDt;
        int contacts = 0;
        while (!resting && remaining > kEpsilon) {
            if (++contacts > 8) {
                t.reason = EndReason::BounceLimit;
                t.end_pos = pos;
                AppendTail(t);
                return t;
            }
            const Vec3 movement = vel * remaining - Vec3{0, 0, 0.5f * kGravity * remaining * remaining};
            auto trace = TraceGrenadeHull(pos, pos + movement, collisions);
            if (!trace) {
                t.reason = EndReason::TraceUnavailable;
                t.end_pos = pos;
                AppendTail(t);
                return t;
            }
            pos = trace->end_pos;
            const float elapsed = remaining * trace->fraction;
            vel.z -= kGravity * elapsed;
            if (!trace->hit)
                break;
            hitThisTick = true;
            t.points.push_back(pos);
            const Vec3 n = trace->normal;
            if (Molotov(kind) && n.z >= kMolotovSlopeZ) {
                impact_detonated = true;
                vel = {};
                break;
            }
            if (++bounce_count > kMaxBounces) {
                t.reason = EndReason::BounceLimit;
                t.end_pos = pos;
                AppendTail(t);
                return t;
            }
            t.bounces.push_back(pos);
            Vec3 next = ClipVelocity(vel, n, 2.0f) * kElasticity;
            if (n.z > kSteepNormalZ) {
                if (next.length_sq() > kSteepSpeedSq) {
                    const float alignment = next.dot(n) / next.length();
                    if (alignment > 0.5f)
                        next = next * (1.5f - alignment);
                }
                if (next.length_sq() < kStopSpeedSq) {
                    next = {};
                    resting = true;
                }
            }
            vel = next;
            pos = pos + n * 0.01f;
            remaining -= elapsed;
        }
        t.end_pos = pos;
        if (hitThisTick && (t.points.empty() || (t.points.back() - pos).length_sq() > 0.25f))
            t.points.push_back(pos);
        if (impact_detonated || (ShouldDetonate(kind, vel, tick) &&
                                 ((kind != GrenadeKind::Smoke && kind != GrenadeKind::Decoy) || resting))) {
            t.reason = EndReason::Detonated;
            t.surface_detonation = impact_detonated || resting;
            AppendTail(t);
            return t;
        }
    }
    t.reason = EndReason::TimedOut;
    AppendTail(t);
    return t;
}

} // namespace arctic::grenades
