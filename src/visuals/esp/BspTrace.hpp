#pragma once
#include "src/aim/AimCore.hpp"

// World-geometry occlusion. The BSP is read from the map VPK on disk rather
// than from schema offsets, so it does not break when a build shifts fields.
namespace bsp_trace {
bool Load(const char* mapName);   // call on map change; safe to call repeatedly
void Unload();
inline bool g_ready = false;
inline bool Ready() { return g_ready; }
bool LeafSolid(aim_core::Vec3 point); // single-point solidity, no sampling
bool Blocked(aim_core::Vec3 eye, aim_core::Vec3 point);
// Length of the solid span along the segment; 0 when clear.
float Thickness(aim_core::Vec3 eye, aim_core::Vec3 point);
const char* DebugPath();
}
