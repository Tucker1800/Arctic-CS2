#pragma once
#include "src/aim/AimCore.hpp"
#include <cstdint>

namespace occlusion {
// false = blocked by a body. true = clear or unknown, so callers never lose
// data when the offsets do not resolve on a given build.
bool Visible(aim_core::Vec3 eye, aim_core::Vec3 point, std::uint64_t ignoreHandle);
// Resolves the local eye and the target origin itself; handle based.
bool VisibleFromLocal(std::uint64_t targetHandle);
// Drop cached results. Call once per tick, before any query.
void ResetCache();
void Invalidate();
}
