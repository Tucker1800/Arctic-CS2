#pragma once
#include <cstdint>

namespace build_compatibility {
    // Advance a build here only after verifying the layout and native entry points it uses.
    inline constexpr int legacySkinBuild = 14193;
    inline constexpr int LIVE = 14201;
    inline constexpr int fixedLayoutBuild = 14194;
    inline constexpr int schemaLayoutBuild = 14194;
    inline constexpr int updatedFrameStageBuild = 14197;
    // Latest observed game build. This is informational only: runtime discovery
    // reports the loaded build; native compatibility requires separate validation.
    inline constexpr int latestKnownBuild = 14201;
    // Build 14198 has its own verified input/camera RVAs. Do not retarget those
    // native hooks to latestKnownBuild until the new binaries have been audited.
    inline constexpr int novemberUpdateBuild = 14198;
    // Build 14201 is the current live client: same gather-movement input path as
    // 14198 with new entry points, verified against TimeDateStamp 0x6B04B843.
    // Later builds are admitted here too; MaintainStrafe re-checks the header
    // pair and bails cleanly if the RVAs no longer line up.
    inline constexpr int movementGatherBuild = 14201;
    // Movement still uses a fixed button address verified only on the older build.
    inline constexpr int movementFrameBuild = 14195;

    // Shared fallback addresses for the supported layouts above.
    inline constexpr uintptr_t buildNumberOffset = 0x6b2d1c;
    inline constexpr uintptr_t localPawnOffset = 0x255eab8;
    inline constexpr uintptr_t fixedEntityListOffset = 40977840;
    inline constexpr uintptr_t legacyEntityListOffset = 0x26f8c08;
    inline constexpr uintptr_t jumpButtonOffset = 0x2238460;
    inline constexpr uintptr_t schemaFrameStageOffset = 0xb6efe0;
    inline constexpr uintptr_t fixedBoneLookupOffset = 0x954090;
    inline constexpr uintptr_t fixedClientTickOffset = 0x398;
    inline constexpr uintptr_t overrideViewOffset = 0xb9e390;
    // CViewSetup orthographic-top bound, NOT camera field of view.
    inline constexpr uintptr_t orthoTopOffset = 0x498;
    inline constexpr uintptr_t cameraInputSlot = 0x2240c80;
    inline constexpr uintptr_t thirdPersonFlagOffset = 0x229;
    inline constexpr uintptr_t enterThirdPersonOffset = 0xb65a70;
    inline constexpr uintptr_t enterFirstPersonOffset = 0xb65990;
    inline constexpr uintptr_t viewMatrixOffset = 39207888;
    inline constexpr uintptr_t viewAnglesOffset = 39275496;

    constexpr bool SupportsRuntimeLayout(int build) {
        return build > 0; // ARCTIC-ANYBUILD
    }
    constexpr bool UsesGatherMovement(int build) {
        return build == updatedFrameStageBuild || build == novemberUpdateBuild || build >= movementGatherBuild;
    }
    constexpr bool UsesFrameMovement(int build) {
        return build == movementFrameBuild || UsesGatherMovement(build);
    }
    constexpr bool SupportsMovementLayout(int build) {
        return build == fixedLayoutBuild || UsesFrameMovement(build);
    }
    constexpr bool SupportsLegacySkins(int build) {
        return build == legacySkinBuild || build == fixedLayoutBuild;
    }
    constexpr uintptr_t FrameStageOffset(int build) {
        if (build == schemaLayoutBuild) return schemaFrameStageOffset;
        if (build == updatedFrameStageBuild) return 0xb628b0;
        if (build == novemberUpdateBuild) return 0xb63350;
        if (build == movementGatherBuild) return 0xb67ea0;
        return 0;
    }
    constexpr bool SupportsNightMode(int build) {
        return SupportsLegacySkins(build) || FrameStageOffset(build) != 0;
    }
    constexpr uintptr_t LegacySkinEntityList(int build) {
        return fixedEntityListOffset; // ARCTIC-ANYBUILD
    }
} // namespace build_compatibility
