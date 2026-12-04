#include <filesystem>
#include <memory>
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace arctic::grenades {
class CollisionMesh;
struct Vec3;
// Locates pak01_dir.vpk, walks the VPK tree to maps/<map>/world_physics.vmdl_c,
// extracts it and returns the PHYS block. Nothing is shipped with the cheat.
bool ReadMapPhysics(const std::string& map, std::string& phys, std::string& error);
// Writes the PHYS payload to %TEMP% for inspection.
std::shared_ptr<const CollisionMesh> BuildMapPhysicsMesh(const std::string& map, std::string& error, std::vector<Vec3>* soupOut = nullptr);
bool DumpMapPhysics(const std::string& map, std::string& error);
bool SaveMapObj(const std::string& map, const std::filesystem::path& objPath, std::string& error);
}

