#include "src/grenades/grenade_prediction.h"
#include <cassert>
#include <algorithm>
#include <limits>
int main() {
    using namespace arctic::grenades;
    CollisionProvider clear;
    clear.hull = [](Vec3, Vec3 end, float radius) -> std::optional<TraceResult> {
        assert(radius == 2.f);
        return TraceResult{1, end, {}, false};
    };
    const Vec3 eye{0, 0, 64};
    auto full = PrepareThrow(eye, {0, 0, 0}, 750, 1, {}, clear);
    auto low = PrepareThrow(eye, {0, 0, 0}, 750, 0, {}, clear);
    auto middle = PrepareThrow(eye, {0, 0, 0}, 750, .55f, {}, clear);
    auto half = PrepareThrow(eye, {0, 0, 0}, 750, .5f, {}, clear);
    assert(full && low && middle && half);
    assert(std::abs(full->position.z - low->position.z - 12) < .001f);
    assert(low->velocity.length() < full->velocity.length());
    assert((middle->position - half->position).length() < .001f);
    auto moving = PrepareThrow(eye, {0, 0, 0}, 750, 1, {100, 0, 0}, clear);
    assert(moving && std::abs(moving->velocity.x - full->velocity.x - 125) < .001f);
    const auto wrapped = ComputeInitialVelocity({350, 0, 0}, 750, 1);
    const auto normal = ComputeInitialVelocity({-10, 0, 0}, 750, 1);
    assert((wrapped - normal).length() < .001f);
    CollisionProvider wall;
    wall.hull = [](Vec3 start, Vec3 end, float) -> std::optional<TraceResult> {
        return TraceResult{.5f, start + (end - start) * .5f, {-1, 0, 0}, true};
    };
    const auto close = PrepareThrow(eye, {0, 0, 0}, 750, 1, {}, wall);
    assert(close && close->position.x < full->position.x && close->position.finite());
    assert(!PrepareThrow(eye, {}, 750, 1, {}, {}));
    assert(!PrepareThrow(eye, {}, 750, std::numeric_limits<float>::quiet_NaN(), {}, clear));
    const auto he = Simulate(eye, full->velocity, GrenadeKind::HE, clear);
    assert(he.valid() && he.duration > 1.5f && he.duration < 1.8f);
    const auto fire = Simulate(eye, full->velocity, GrenadeKind::Molotov, clear);
    assert(fire.valid() && fire.duration > 2.f && fire.duration < 2.05f && !fire.surface_detonation);
    CollisionProvider floor;
    floor.hull = [](Vec3 start, Vec3 end, float radius) -> std::optional<TraceResult> {
        if (end.z < radius && end.z < start.z) {
            const float f = std::clamp((start.z - radius) / (start.z - end.z), 0.f, 1.f);
            return TraceResult{f, start + (end - start) * f, {0, 0, 1}, true};
        }
        return TraceResult{1, end, {}, false};
    };
    const auto landed = Simulate(eye, {30, 0, -100}, GrenadeKind::Molotov, floor);
    assert(landed.valid() && landed.surface_detonation && landed.duration < 2);
}
