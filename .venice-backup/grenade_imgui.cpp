#include "grenade_imgui.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace arctic::grenades {
    namespace {
        constexpr float kPi = 3.14159265358979323846f;
        constexpr float kTau = 2.0f * kPi;
        constexpr int kRingSegments = 72;
        constexpr int kArcSteps = 28;

        bool FiniteAngles(Angles a) {
            return std::isfinite(a.pitch) && std::isfinite(a.yaw) && std::isfinite(a.roll);
        }

        bool ProjectFinite(const WorldToScreenFn& project, Vec3 world, ImVec2& screen) {
            if (!world.finite() || !project(world, screen)) return false;
            return std::isfinite(screen.x) && std::isfinite(screen.y);
        }

        ImU32 ScaleAlpha(ImU32 colour, float factor) {
            if (!std::isfinite(factor)) factor = 0.0f;
            const float alpha = static_cast<float>((colour >> IM_COL32_A_SHIFT) & 0xFFu)
                * std::clamp(factor, 0.0f, 1.0f);
            return (colour & ~IM_COL32_A_MASK)
                | (static_cast<ImU32>(alpha) << IM_COL32_A_SHIFT);
        }

        float SafeThickness(float value) {
            return std::isfinite(value) ? std::clamp(value, 0.5f, 12.0f) : 1.8f;
        }

        // Smoke and Inferno are the only effect kinds; anything else is treated as fire.
        bool IsFire(EffectKind kind) { return kind != EffectKind::Smoke; }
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
            state.base_throw_velocity, state.throw_strength, state.player_velocity);
        return Simulate(state.spawn_position, velocity, state.kind, collisions);
    }

    void DrawGrenadeTrajectory(const Trajectory& trajectory,
        const WorldToScreenFn& project,
        const TrajectoryRenderStyle& style) {
        if (!style.enabled || !project || !trajectory.valid() || trajectory.points.size() < 2)
            return;
        ImDrawList* draw = ImGui::GetBackgroundDrawList();
        if (!draw) return;
        const float thickness = SafeThickness(style.thickness);
        for (std::size_t i = 1; i < trajectory.points.size(); ++i) {
            ImVec2 a{}, b{};
            if (ProjectFinite(project, trajectory.points[i - 1], a) &&
                ProjectFinite(project, trajectory.points[i], b))
                draw->AddLine(a, b, style.path_colour, thickness);
        }
        for (Vec3 point : trajectory.bounces) {
            ImVec2 p{};
            if (ProjectFinite(project, point, p))
                draw->AddCircleFilled(p, 3.5f, style.marker_colour);
        }
        ImVec2 end{};
        if (ProjectFinite(project, trajectory.end_pos, end))
            draw->AddCircle(end, 7.0f, style.path_colour, 24, thickness);
    }

    void DrawLiveEffect(const LiveEffect& effect, const EffectTimer& timer,
        const WorldToScreenFn& project, const EffectRenderStyle& style) {
        if (!style.enabled || !project || !effect.center.finite() ||
            !std::isfinite(effect.radius) || effect.radius < 4.0f || effect.radius > 4096.0f)
            return;
        ImDrawList* draw = ImGui::GetBackgroundDrawList();
        if (!draw) return;

        // Do not infer elapsed time from an unknown tick origin.
        const bool known = timer.known && std::isfinite(timer.remaining);
        const float remaining = known ? std::max(0.0f, timer.remaining) : 0.0f;
        float fade = known ? std::clamp(remaining / 3.0f, 0.0f, 1.0f) : 1.0f;
        if (known && remaining < 2.0f)
            fade *= 0.72f + 0.28f * std::sin(static_cast<float>(ImGui::GetTime()) * 9.0f);

        const float thickness = SafeThickness(style.thickness);
        const bool fire = IsFire(effect.kind);
        const ImU32 strong = ScaleAlpha(fire ? style.fire : style.smoke, fade);
        const ImU32 faint = ScaleAlpha(fire ? style.fire_fade : style.smoke_fade, fade);

        // Project each world-space sample independently: no screen-space radius guess.
        constexpr float lift = 1.5f;
        const auto at = [&](float angle) {
            return Vec3{ effect.center.x + std::cos(angle) * effect.radius,
                        effect.center.y + std::sin(angle) * effect.radius,
                        effect.center.z + lift };
            };

        std::array<ImVec2, kRingSegments> ring{};
        std::array<bool, kRingSegments> seen{};
        int visible = 0;
        for (int i = 0; i < kRingSegments; ++i) {
            const float angle = kTau * static_cast<float>(i) / static_cast<float>(kRingSegments);
            seen[i] = ProjectFinite(project, at(angle), ring[i]);
            if (seen[i]) ++visible;
        }

        // Timer anchor uses the projected ring top, then clamps into the viewport so
        // a large or partly off-screen effect cannot push the text out of bounds.
        if (style.timer) {
            ImVec2 center{};
            if (ProjectFinite(project, effect.center, center)) {
                float top = center.y;
                for (int i = 0; i < kRingSegments; ++i)
                    if (seen[i]) top = std::min(top, ring[i].y);
                char buffer[24]{};
                if (known) std::snprintf(buffer, sizeof(buffer), "%.1fs", remaining);
                else std::snprintf(buffer, sizeof(buffer), "--");
                const ImVec2 size = ImGui::CalcTextSize(buffer);
                const ImVec2 display = ImGui::GetIO().DisplaySize;
                const ImVec2 where(
                    std::clamp(center.x - size.x * 0.5f, 2.0f, std::max(2.0f, display.x - size.x - 2.0f)),
                    std::clamp(top - size.y - 6.0f, 2.0f, std::max(2.0f, display.y - size.y - 2.0f)));
                draw->AddText(ImVec2(where.x + 1.0f, where.y + 1.0f),
                    IM_COL32(0, 0, 0, 190), buffer);
                draw->AddText(where, ScaleAlpha(style.text, fade), buffer);
            }
        }

        if (visible < 2) return;

        // A convex fill is valid only if every perimeter vertex projected.
        if (style.fill && visible == kRingSegments)
            draw->AddConvexPolyFilled(ring.data(), kRingSegments, ScaleAlpha(faint, 0.42f));

        if (!style.ring) return;
        for (int i = 0; i < kRingSegments; ++i) {
            const int next = (i + 1) % kRingSegments;
            if (seen[i] && seen[next])
                draw->AddLine(ring[i], ring[next], faint, thickness);
        }

        const float arcDegrees = std::isfinite(style.arc_degrees)
            ? std::clamp(style.arc_degrees, 0.0f, 360.0f) : 0.0f;
        const float spinSpeed = std::isfinite(style.spin_speed) ? style.spin_speed : 0.0f;
        if (arcDegrees <= 0.0f) return;
        const float sweep = arcDegrees * (kPi / 180.0f);
        const float spin = std::fmod(static_cast<float>(ImGui::GetTime()) * spinSpeed * kTau, kTau);
        ImVec2 previous{};
        bool havePrevious = false;
        for (int i = 0; i <= kArcSteps; ++i) {
            ImVec2 point{};
            if (!ProjectFinite(project, at(spin + sweep * static_cast<float>(i) /
                static_cast<float>(kArcSteps)), point)) {
                havePrevious = false;
                continue;
            }
            if (havePrevious)
                draw->AddLine(previous, point, strong, thickness * 1.7f);
            previous = point;
            havePrevious = true;
            if (i == kArcSteps)
                draw->AddCircleFilled(point, thickness * 1.9f, strong);
        }
    }
} // namespace arctic::grenades