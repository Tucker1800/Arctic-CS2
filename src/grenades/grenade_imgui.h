#pragma once
// Trajectory-only render adapter for Dear ImGui. No lineup persistence or capture.
#include "grenade_prediction.h"
#include "imgui.h"
#include <functional>
#include <optional>

namespace arctic::grenades {

// Fill these values using validated live game state. Ordinary CS2 GSI
// supplies the map name but not the position / view angles required here.
struct LiveThrowFrame {
    bool available = false;
    Vec3 spawn_position{};
    Angles view_angles{};
    Vec3 player_velocity{};
    GrenadeKind kind = GrenadeKind::Smoke;
    float throw_strength = 1.0f;
    float base_throw_velocity = 750.0f;
};

using WorldToScreenFn = std::function<bool(Vec3, ImVec2&)>;

struct TrajectoryRenderStyle {
    bool enabled = false;
    ImU32 path_colour = IM_COL32(121,183,247,242);
    ImU32 marker_colour = IM_COL32(238,244,255,245);
    float thickness = 2.0f;
};

// Returns nullopt when the live snapshot is incomplete. Simulation itself
// reports TraceUnavailable if no verified scene collision source was supplied.
std::optional<Trajectory> PredictLiveTrajectory(const LiveThrowFrame& throw_frame,
                                                const CollisionProvider& collisions);

// Call after ImGui::NewFrame() and before ImGui::Render(), in the overlay pass.
void DrawGrenadeTrajectory(const Trajectory& trajectory,
                           const WorldToScreenFn& world_to_screen,
                           const TrajectoryRenderStyle& style);

} // namespace arctic::grenades
