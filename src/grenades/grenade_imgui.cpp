#include "grenade_imgui.h"
#include <cmath>

namespace arctic::grenades {
namespace {
bool FiniteAngles(Angles a) {
    return std::isfinite(a.pitch) && std::isfinite(a.yaw) && std::isfinite(a.roll);
}
} // namespace

std::optional<Trajectory> PredictLiveTrajectory(const LiveThrowFrame& state,
                                                const CollisionProvider& collisions) {
    if (!state.available || !state.spawn_position.finite() ||
        !state.player_velocity.finite() || !FiniteAngles(state.view_angles) ||
        !std::isfinite(state.throw_strength) || !std::isfinite(state.base_throw_velocity) ||
        state.throw_strength < 0.0f || state.throw_strength > 1.0f ||
        state.base_throw_velocity <= 0.0f)
        return std::nullopt;
    const Vec3 velocity = ComputeInitialVelocity(state.view_angles,
        state.base_throw_velocity,state.throw_strength,state.player_velocity);
    return Simulate(state.spawn_position,velocity,state.kind,collisions);
}

void DrawGrenadeTrajectory(const Trajectory& trajectory,
                           const WorldToScreenFn& project,
                           const TrajectoryRenderStyle& style) {
    if (!style.enabled || !project || !trajectory.valid() || trajectory.points.size() < 2)
        return;
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    if (!draw) return;
    for (std::size_t i=1; i<trajectory.points.size(); ++i) {
        ImVec2 a{},b{};
        if (project(trajectory.points[i-1],a) && project(trajectory.points[i],b))
            draw->AddLine(a,b,style.path_colour,style.thickness);
    }
    for (Vec3 point : trajectory.bounces) {
        ImVec2 p{};
        if (project(point,p)) draw->AddCircleFilled(p,3.5f,style.marker_colour);
    }
    ImVec2 end{};
    if (project(trajectory.end_pos,end))
        draw->AddCircle(end,7.0f,style.path_colour,24,style.thickness);
}
} // namespace arctic::grenades
