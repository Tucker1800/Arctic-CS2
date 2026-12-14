#pragma once
#include <cstdint>
#include <functional>
#include "src/aim/AimCore.hpp"

namespace arctic::souls {

struct Settings {
    bool enabled = false;
    bool dissolve = true; // engine particle bound to the corpse (layer 1)
    bool wisps = true;    // rising soul wisps drawn by us (layer 2)
    bool onlyMyKills = true;
    int wispCount = 22;
    float wispLife = 1.9f;
    float wispRise = 48.0f;
    float wispSpread = 24.0f;
    float wispSize = 3.2f;
    float color[3] = {0.62f, 0.78f, 1.00f}; // periwinkle
    int colorControlPoint = 2;              // reference uses CP2 for fade.vpcf
    char particlePath[128] = "particles/embedded/fade.vpcf";
};

extern Settings settings;

using WorldToScreen = std::function<bool(const aim_core::Vec3&, float&, float&)>;

void Init(); // resolve engine calls; safe to call every frame
void Observe(uintptr_t pawn, int health, const aim_core::Vec3& origin, const aim_core::Vec3& velocity,
             bool killedByLocal);
void Render(const WorldToScreen& w2s);
void Reset();
const char* Status();
} // namespace arctic::souls
