#pragma once
#include <cstdint>

namespace build_compatibility {
// Advance a build here only after verifying the layout and native entry points it uses.
inline constexpr int legacySkinBuild = 14193;
inline constexpr int fixedLayoutBuild = 14194;
inline constexpr int schemaLayoutBuild = 14195;

// Shared fallback addresses for the supported layouts above.
inline constexpr uintptr_t buildNumberOffset = 0x6ba028;
inline constexpr uintptr_t localPawnOffset = 0x25698c8;
inline constexpr uintptr_t fixedEntityListOffset = 41020200;
inline constexpr uintptr_t legacyEntityListOffset = 41020168;
inline constexpr uintptr_t jumpButtonOffset = 0x2238460;
inline constexpr uintptr_t schemaFrameStageOffset = 0xb6ee70;
inline constexpr uintptr_t fixedBoneLookupOffset = 0x954090;
inline constexpr uintptr_t fixedClientTickOffset = 0x398;
inline constexpr uintptr_t overrideViewOffset = 0xb9e220;
inline constexpr uintptr_t renderFovOffset = 0x498;
inline constexpr uintptr_t cameraInputSlot = 0x223fc90;
inline constexpr uintptr_t thirdPersonFlagOffset = 0x229;
inline constexpr uintptr_t enterThirdPersonOffset = 0xb65900;
inline constexpr uintptr_t enterFirstPersonOffset = 0xb65820;

constexpr bool SupportsRuntimeLayout(int build) {
    return build == fixedLayoutBuild || build == schemaLayoutBuild;
}
constexpr bool SupportsLegacySkins(int build) {
    return build == legacySkinBuild || build == fixedLayoutBuild;
}
constexpr bool SupportsNightMode(int build) {
    return SupportsLegacySkins(build) || build == schemaLayoutBuild;
}
constexpr uintptr_t LegacySkinEntityList(int build) {
    return build == fixedLayoutBuild ? fixedEntityListOffset : legacyEntityListOffset;
}
}
