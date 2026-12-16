#pragma once
#include <cstdint>

// Selected fields from https://github.com/sezzyaep/CS2-OFFSETS
// info.json: build 14194, generated 2026-10-30T22:27:00.351724900+00:00.
// offsets.hpp: engine2_dll/client_dll; client_dll.hpp:
// C_BaseEntity, C_CSPlayerPawn, CCSPlayer_BulletServices.
namespace misc_offsets {
inline constexpr uintptr_t health = 0x34C;
inline constexpr uintptr_t bulletServices = 0x1570;
inline constexpr uintptr_t totalHitsOnServer = 0x48;
}
