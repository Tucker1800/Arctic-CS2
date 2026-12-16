#pragma once
// Arctic-CS2: game-independent grenade prediction math (C++17).
// Does not read process memory, invoke game-engine functions, or render a UI.
#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace arctic::grenades {

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    constexpr Vec3() = default;
    constexpr Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    constexpr Vec3 operator+(Vec3 b) const {
        return {x + b.x, y + b.y, z + b.z};
    }
    constexpr Vec3 operator-(Vec3 b) const {
        return {x - b.x, y - b.y, z - b.z};
    }
    constexpr Vec3 operator*(float s) const {
        return {x * s, y * s, z * s};
    }
    float dot(Vec3 b) const {
        return x * b.x + y * b.y + z * b.z;
    }
    float length_sq() const {
        return dot(*this);
    }
    float length() const {
        return std::sqrt(length_sq());
    }
    bool finite() const {
        return std::isfinite(x) && std::isfinite(y) && std::isfinite(z);
    }
};

struct Angles {
    float pitch = 0.0f, yaw = 0.0f, roll = 0.0f;
};
struct CameraPose {
    Vec3 eye, forward;
    Angles angles;
};
// Recover one coherent eye/direction snapshot from the matrix used to draw.
std::optional<CameraPose> CameraFromViewProjection(const float* matrix, Vec3 playerOrigin);
enum class GrenadeKind : uint8_t { Flashbang, HE, Smoke, Molotov, Decoy, Incendiary };
enum class ThrowType : uint8_t { Normal, JumpThrow };
enum class EndReason : uint8_t { Detonated, BounceLimit, TimedOut, TraceUnavailable, InvalidInput };

struct TraceResult {
    float fraction = 1.0f; // [0, 1]
    Vec3 end_pos{};
    Vec3 normal{};
    bool hit = false;
};

// Inject a verified map collision source. Hull trace can be supplied when available;
// otherwise the simulator falls back to five offset rays. A missing query returns nullopt.
using TraceRayFn = std::function<std::optional<TraceResult>(Vec3 start, Vec3 end)>;
using TraceHullFn = std::function<std::optional<TraceResult>(Vec3 start, Vec3 end, float radius)>;
struct CollisionProvider {
    TraceRayFn ray;
    TraceHullFn hull;
};

struct Trajectory {
    std::vector<Vec3> points;
    std::vector<Vec3> bounces;
    Vec3 end_pos{};
    EndReason reason = EndReason::InvalidInput;
    bool surface_detonation = false;
    float duration = 0.f;
    bool valid() const {
        return reason == EndReason::Detonated;
    }
};

constexpr float kSimDt = 1.0f / 64.0f;
constexpr int kMaxTicks = 1024;
constexpr float kGravity = 320.0f;
void SetSimGravity(float unitsPerSecondSquared);
float SimGravity();
constexpr float kElasticity = 0.45f;
constexpr float kHullRadius = 2.0f;
std::optional<GrenadeKind> FromDefinitionIndex(uint16_t id);
float DefaultThrowSpeed(GrenadeKind kind);
float PreviewRadius(GrenadeKind kind);
const char* RadiusLabel(GrenadeKind kind);
Vec3 ForwardFromAngles(Angles angles);
Vec3 ComputeInitialVelocity(Angles angles, float base_velocity, float strength, Vec3 inherited_player_velocity = {});
struct ThrowLaunch {
    Vec3 position, velocity;
};
// Strength-dependent release height and a swept clearance check, based on
// Vesta's sample_throw. See Licenses/Vesta-Apache-2.0.txt.
std::optional<ThrowLaunch> PrepareThrow(Vec3 eye, Angles angles, float base_velocity, float strength,
                                        Vec3 player_velocity, const CollisionProvider& collisions);
Vec3 ClipVelocity(Vec3 velocity, Vec3 normal, float overbounce = 2.0f);
std::optional<TraceResult> TraceGrenadeHull(Vec3 start, Vec3 end, const CollisionProvider& collisions);
Trajectory Simulate(Vec3 start, Vec3 initial_velocity, GrenadeKind kind, const CollisionProvider& collisions);

} // namespace arctic::grenades
