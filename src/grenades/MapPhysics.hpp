#pragma once
#include <cstdint>
#include <string>

namespace arctic::grenades {
// Locates pak01_dir.vpk, walks the VPK tree to maps/<map>/world_physics.vmdl_c,
// extracts it and returns the PHYS block. Nothing is shipped with the cheat.
bool ReadMapPhysics(const std::string& map, std::string& phys, std::string& error);
// Writes the PHYS payload to %TEMP% for inspection.
bool DumpMapPhysics(const std::string& map, std::string& error);
}
