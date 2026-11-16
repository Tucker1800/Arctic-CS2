#pragma once
// Trajectory-only render adapter for Dear ImGui. No lineup persistence or capture.
#include "grenade_effects.h"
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
        ImU32 path_colour = IM_COL32(121, 183, 247, 242);
        ImU32 marker_colour = IM_COL32(238, 244, 255, 245);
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

    // Rotating ground ring plus countdown for a deployed smoke or fire. The ring is
    // sampled in world space so it stays a circle under any camera pitch; the
    // countdown falls back to "--" when the tick origin is unknown.
    struct EffectRenderStyle {
        bool enabled = false;
        bool ring = true;
        bool fill = true;
        bool timer = true;
        float thickness = 1.8f;
        float arc_degrees = 110.0f;
        float spin_speed = 1.7f;   // revolutions per second
        ImU32 smoke = IM_COL32(186, 214, 238, 225);
        ImU32 smoke_fade = IM_COL32(186, 214, 238, 60);
        ImU32 fire = IM_COL32(255, 142, 58, 235);
        ImU32 fire_fade = IM_COL32(255, 118, 40, 65);
        ImU32 text = IM_COL32(255, 255, 255, 240);
    };

    void DrawLiveEffect(const LiveEffect& effect, const EffectTimer& timer,
        const WorldToScreenFn& project, const EffectRenderStyle& style);

} // namespace arctic::grenades