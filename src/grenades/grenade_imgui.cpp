#include "grenade_imgui.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include "../menu/EspVisualStyle.hpp"


namespace arctic::grenades {


    namespace {

        bool FiniteAngles(Angles a) {
            return std::isfinite(a.pitch) && std::isfinite(a.yaw) && std::isfinite(a.roll);
        }

        constexpr int kRingSegments = 72;
        constexpr int kArcSteps = 28;

        bool ProjectFinite(const WorldToScreenFn& project, Vec3 world, ImVec2& screen) {
            if (!world.finite() || !project(world, screen)) return false;
            return std::isfinite(screen.x) && std::isfinite(screen.y);
        }

        ImU32 ScaleAlpha(ImU32 colour, float factor) {
            if (!std::isfinite(factor)) factor = 0.0f;
            const float alpha = static_cast<float>((colour >> IM_COL32_A_SHIFT) & 0xFFu)
                * std::clamp(factor, 0.0f, 1.0f);
            return (colour & ~IM_COL32_A_MASK) | (static_cast<ImU32>(alpha) << IM_COL32_A_SHIFT);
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
        for (std::size_t i = 1; i < trajectory.points.size(); ++i) {
            ImVec2 a{}, b{};
            if (project(trajectory.points[i - 1], a) && project(trajectory.points[i], b))
                draw->AddLine(a, b, style.path_colour, style.thickness);
        }
        for (Vec3 point : trajectory.bounces) {
            ImVec2 p{};
            if (project(point, p)) draw->AddCircleFilled(p, 3.5f, style.marker_colour);
        }
        ImVec2 end{};
        if (project(trajectory.end_pos, end))
            draw->AddCircle(end, 7.0f, style.path_colour, 24, style.thickness);
    }

    void DrawLiveEffect(const LiveEffect& effect, const EffectTimer& timer,
        const WorldToScreenFn& project, const EffectRenderStyle& style) {
        if (!style.enabled || !project || !effect.center.finite()) return;
        // A freshly detonated inferno reports fireCount 0 for a tick or two, so a
        // zero radius is normal and must not cull the effect.
        float radius = effect.radius;
        if (!std::isfinite(radius) || radius < 4.0f)
            radius = effect.kind == EffectKind::Smoke ? 24.0f : 70.0f;
        if (radius > 4096.0f) radius = 4096.0f;
        ImDrawList* draw = ImGui::GetBackgroundDrawList();
        if (!draw) return;

        const bool known = timer.known && std::isfinite(timer.remaining);
        const float remaining = known ? std::max(0.0f, timer.remaining) : 0.0f;
        // Floor the fade: an inherited firstSeen can leave no time at all, and a
        // zero alpha ring is indistinguishable from no ring.
        float fade = known ? std::max(0.35f, std::clamp(remaining / 3.0f, 0.0f, 1.0f)) : 1.0f;
        if (known && remaining < 2.0f)
            fade *= 0.72f + 0.28f * std::sin(static_cast<float>(ImGui::GetTime()) * 9.0f);

        const float thickness = std::isfinite(style.thickness) ? std::clamp(style.thickness, 0.5f, 12.0f) : 1.8f;
        const bool fire = effect.kind != EffectKind::Smoke;
        const ImU32 strong = ScaleAlpha(fire ? style.fire : style.smoke, fade);
        const ImU32 faint = ScaleAlpha(fire ? style.fire_fade : style.smoke_fade, fade);

        constexpr float lift = 1.5f;
        const auto at = [&](float angle) {
            return Vec3{ effect.center.x + std::cos(angle) * radius,
                        effect.center.y + std::sin(angle) * radius,
                        effect.center.z + lift };
            };

        std::array<ImVec2, kRingSegments> ring{};
        std::array<bool, kRingSegments> seen{};
        int visible = 0;
        for (int i = 0; i < kRingSegments; ++i) {
            const float angle = 6.2831853f * static_cast<float>(i) / static_cast<float>(kRingSegments);
            seen[i] = ProjectFinite(project, at(angle), ring[i]);
            if (seen[i]) ++visible;
        }


        // Draw the countdown using the same style as Player Name ESP.
        ImVec2 center{};
        if (style.timer && ProjectFinite(project, effect.center, center)) {
            float top = center.y;

            for (int i = 0; i < kRingSegments; ++i) {
                if (seen[i])
                    top = std::min(top, ring[i].y);
            }

            char buffer[32]{};
            const char* label = fire ? "FIRE" : "SMOKE";

            if (known)
                std::snprintf(buffer, sizeof(buffer),
                    "%s %.1fs", label, remaining);
            else
                std::snprintf(buffer, sizeof(buffer),
                    "%s --", label);

            ImFont* font = ImGui::GetFont();
            const float fontSize = 13.0f;
            const float scale = 1.0f;

            // NameTag positions itself above the supplied top.
            const ImVec2 measured =
                font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, buffer);

            const float tagWidth = measured.x + 14.0f * scale;
            const float tagHeight = fontSize + 7.0f * scale;

            const ImVec2 view = ImGui::GetIO().DisplaySize;

            const float centreX = std::clamp(
                center.x,
                tagWidth * 0.5f + 2.0f,
                std::max(tagWidth * 0.5f + 2.0f,
                    view.x - tagWidth * 0.5f - 2.0f)
            );

            const float tagTop = std::clamp(
                top,
                tagHeight + 9.0f,
                std::max(tagHeight + 9.0f, view.y - 2.0f)
            );

            esp_style::NameTag(
                draw,
                font,
                fontSize,
                buffer,
                centreX,
                tagTop,
                ScaleAlpha(style.text, fade),
                scale
            );
        }


        if (visible < 2) return;
        if (style.fill && visible == kRingSegments)
            draw->AddConvexPolyFilled(ring.data(), kRingSegments, ScaleAlpha(faint, 0.42f));
        if (!style.ring) return;
        for (int i = 0; i < kRingSegments; ++i) {
            const int next = (i + 1) % kRingSegments;
            if (seen[i] && seen[next]) draw->AddLine(ring[i], ring[next], faint, thickness);
        }

        // Style fields are caller-supplied, so a NaN arc or spin would leave the
        // whole sweep with no geometry at all.
        const float sweep = (std::isfinite(style.arc_degrees) ? std::clamp(style.arc_degrees, 0.0f, 360.0f) : 110.0f)
            * 0.0174532925f;
        if (sweep <= 0.0f) return;
        const float rate = std::isfinite(style.spin_speed) ? style.spin_speed : 1.7f;
        const float spin = std::fmod(static_cast<float>(ImGui::GetTime()) * rate * 6.2831853f, 6.2831853f);
        ImVec2 previous{};
        bool havePrevious = false;
        for (int i = 0; i <= kArcSteps; ++i) {
            ImVec2 point{};
            if (!ProjectFinite(project, at(spin + sweep * static_cast<float>(i) / static_cast<float>(kArcSteps)), point)) {
                havePrevious = false;
                continue;
            }
            if (havePrevious) draw->AddLine(previous, point, strong, thickness * 1.7f);
            previous = point;
            havePrevious = true;
            if (i == kArcSteps) draw->AddCircleFilled(point, thickness * 1.9f, strong);
        }
    }
} // namespace arctic::grenades