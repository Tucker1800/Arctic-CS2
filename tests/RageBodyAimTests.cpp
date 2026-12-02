#include "imgui.h"
#include "src/rage/RageSettings.hpp"
#include <cassert>
#include <string>

int main() {
    rage::Settings value;
    for (std::uint32_t mask = 1; mask <= 31; ++mask) {
        value.hitboxes = mask;
        value.forceBodyAim = false;
        assert(rage::EffectiveHitboxes(value) == mask);
        value.forceBodyAim = true;
        const auto body = rage::EffectiveHitboxes(value);
        assert(body && !(body & (rage::HitboxHead | rage::HitboxNeck)));
        const auto selected = mask & (rage::HitboxChest | rage::HitboxStomach | rage::HitboxPelvis);
        if (selected) assert(body == selected);
        assert(value.hitboxes == mask);
    }
    bool visited = false;
    rage::Visit(value, [&](const char* key, auto&) {
        if (std::string(key) == "rage.forceBodyAim") visited = true;
    });
    assert(visited);
}
