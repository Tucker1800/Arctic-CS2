#pragma once
// Saved position-and-aim grenade lineups; no dependency on the game SDK or UI.
#include "grenade_prediction.h"
#include <cstddef>
#include <string>
#include <vector>

namespace arctic::grenades {
struct Lineup {
    std::string name;
    std::string map;
    Vec3 stand_position{};
    Angles aim_angles{};
    Vec3 aim_target{};
    ThrowType throw_type = ThrowType::Normal;
};

class LineupStore {
public:
    const std::vector<Lineup>& All() const { return lineups_; }
    bool Capture(std::string name, std::string map, Vec3 stand_position,
                 Vec3 eye_position, Angles aim, ThrowType type);
    const Lineup* Nearest(const std::string& map, Vec3 player_position,
                          float max_distance = 500.0f) const;
    bool Remove(std::size_t index);
    bool Save(const std::string& filepath, std::string* error = nullptr) const;
    bool Load(const std::string& filepath, std::string* error = nullptr);
private:
    std::vector<Lineup> lineups_;
};
} // namespace arctic::grenades
