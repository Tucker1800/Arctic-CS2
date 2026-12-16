#pragma once
#include <algorithm>
#include <cmath>

// Portable air-strafe solve. Pure math, no game state, so it is directly
// testable.
//
// AirAccelerate adds min(addspeed, A) along the wish direction, where
// A = air_accelerate * dt * wish_speed * surface_friction and addspeed is
// clamped to 30 minus the velocity projection. Maximum gain per tick therefore
// needs a wish direction whose projection onto the velocity is exactly
// 30 - A. At bhop speeds that lands just past perpendicular, around 92
// degrees: the wish is almost pure A or D, never along the view.
namespace strafe_solver {
inline constexpr float rad = 0.017453292519943295f;
inline constexpr float deg = 57.29577951308232f;
inline constexpr float air_cap = 30.f;
inline constexpr float min_speed = 15.f;

struct Vec2 { float x{}, y{}; };

inline float length(Vec2 v) { return std::hypot(v.x, v.y); }

// World-space wish direction -> command axes. Side move is left-positive and
// yaw is the view angle in degrees, so forward is the dot with the view
// forward and left is the dot with the view right.
inline bool axes(Vec2 velocity, float yaw, float budget, int side, Vec2& out) {
    if (!std::isfinite(velocity.x) || !std::isfinite(velocity.y) || !std::isfinite(yaw)) return false;
    if (!std::isfinite(budget) || budget <= 0.f) return false;
    const float speed = length(velocity);
    if (!std::isfinite(speed)) return false;
    if (speed < min_speed) { out = { 1.f, 0.f }; return true; }
    const float cosine = std::clamp((air_cap - budget) / speed, -1.f, 1.f);
    const float theta = std::acos(cosine) * (side < 0 ? -1.f : 1.f);
    const float c = std::cos(theta), s = std::sin(theta);
    const float vx = velocity.x / speed, vy = velocity.y / speed;
    const float wx = vx * c - vy * s, wy = vx * s + vy * c;
    const float cy = std::cos(yaw * rad), sy = std::sin(yaw * rad);
    out = { wx * cy + wy * sy, -wx * sy + wy * cy };
    return std::isfinite(out.x) && std::isfinite(out.y);
}

// A held key always wins. With no key the turn steers toward the view so the
// strafe does not fight the crosshair; the dead band stops a tick-by-tick
// flip while the velocity is already aligned.
inline int choose_side(Vec2 velocity, float yaw, int pressed_side, int last_side) {
    if (pressed_side != 0) return pressed_side;
    const float speed = length(velocity);
    const int fallback = last_side != 0 ? last_side : 1;
    if (!std::isfinite(speed) || speed < min_speed) return fallback;
    const float cross = (velocity.x / speed) * std::sin(yaw * rad) -
                        (velocity.y / speed) * std::cos(yaw * rad);
    if (std::fabs(cross) < 0.05f) return fallback;
    return cross > 0.f ? 1 : -1;
}
} // namespace strafe_solver