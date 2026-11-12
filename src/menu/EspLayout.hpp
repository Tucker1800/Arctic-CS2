#pragma once
#include <array>

namespace esp_layout {
enum Element { Name, Health, Armor, Details, Count };
inline constexpr std::array<const char*, Count> keys{"name","health","armor","details"};

struct Placement {
    float x = 0.f;
    float y = 0.f;
    float scale = 1.f;
};

using Layout = std::array<Placement, Count>;
}
