#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>
#include "grenade_prediction.h"

namespace arctic::grenades {
class CollisionMesh;

bool ReadMapPhysics(const std::string& map, std::string& phys, std::string& error);
std::shared_ptr<const CollisionMesh> BuildMapPhysicsMesh(const std::string& map, std::string& error,
                                                         std::vector<Vec3>* soupOut = nullptr);
bool DumpMapPhysics(const std::string& map, std::string& error);
bool SaveMapObj(const std::string& map, const std::filesystem::path& objPath, std::string& error);

// Cached. Prefers maps/<map>.obj (exact topology), falls back to the embedded PHYS blob.
std::shared_ptr<const CollisionMesh> GetMapMesh(const std::string& map, std::string& error);
// Mesh provider if geometry loaded, otherwise a flat-floor approximation.
CollisionProvider MakeMapProvider(const std::string& map, float floorHeight, std::string& error);
} // namespace arctic::grenades
