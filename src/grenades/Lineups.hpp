#pragma once
#include "src/aim/AimCore.hpp"
#include <string>
#include <vector>

// Saved "stand here" markers for grenade practice. Position only; view angles
// are not read back because no stable global is exposed.
namespace lineups {
struct Entry {
    std::string map;
    aim_core::Vec3 position;
    int grenade = 0;
    std::string name;
};

void Load();
void Save();
const std::vector<Entry>& All();
// Live map name, empty when the game is not attached.
const std::string& CurrentMap();

// Reads the local pawn origin and the current map itself.
bool CaptureHere(int grenade, const char* name);
void Remove(int index);

// Nearest saved position for this map within `radius`, or -1.
int Match(aim_core::Vec3 position, float radius);
} // namespace lineups
