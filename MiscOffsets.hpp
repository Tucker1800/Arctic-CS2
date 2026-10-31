#pragma once
#include <cstdint>

// Selected fields from https://github.com/sezzyaep/CS2-OFFSETS
// info.json: build 14194, generated 2026-10-30T22:27:00.351724900+00:00.
// offsets.hpp: engine2_dll/client_dll; client_dll.hpp:
// C_BaseEntity, C_CSPlayerPawn, CCSPlayer_BulletServices.
namespace misc_offsets {
inline constexpr int expectedBuild = 14194;
inline constexpr uintptr_t buildNumber = 0x6BA028;
inline constexpr uintptr_t localPawn = 0x25698C8;
inline constexpr uintptr_t health = 0x34C;
inline constexpr uintptr_t bulletServices = 0x1570;
inline constexpr uintptr_t totalHitsOnServer = 0x48;
// buttons.hpp from the same build-14194 dump. Native encoding is build-pinned.
inline constexpr uintptr_t jumpButton = 0x2238460;
}
