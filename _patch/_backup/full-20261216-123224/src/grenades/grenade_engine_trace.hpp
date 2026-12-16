#pragma once
// ARCTIC-GRENADE-ENGINE-TRACE: exact collision straight from the engine.
// Header-only so no .vcxproj edit is required.
//
// TO FINISH (two edits, both marked ADAPT below):
//   1) EngineHull(): forward to the same trace helper the aimbot uses for
//      visibility. Requirements:
//        - swept HULL, extents {-r,-r,-r} .. {r,r,r}
//        - mask MASK_SOLID (0x420B); a mask of 0 returns no hits
//        - filter skips ONLY the local pawn
//        - fill end / normal / fraction, return true on hit
//   2) EngineTraceReady(): return true once EngineHull works.
// Until then this provider is inert and the map/floor path is used unchanged.
#include "grenade_prediction.h"

namespace arctic::grenades {

inline bool EngineHull(const Vec3& from, const Vec3& to, float radius,
                       Vec3& end, Vec3& normal, float& fraction) {
    (void)from; (void)to; (void)radius; (void)end; (void)normal; (void)fraction;
    // ADAPT (1/2): replace this body, keep the signature.
    return false;
}

inline bool EngineTraceReady() {
    // ADAPT (2/2): return true once EngineHull() is wired, e.g. from a single
    // downward probe trace at spawn: static const bool ready = ...;
    return false;
}

inline CollisionProvider MakeEngineProvider() {
    CollisionProvider p;
    p.hull = [](Vec3 a, Vec3 b, float r) -> std::optional<TraceResult> {
        TraceResult t{};
        t.end_pos = b;
        t.fraction = 1.0f;
        Vec3 e = b, n{};
        float f = 1.0f;
        if (!EngineHull(a, b, r, e, n, f)) return t;
        t.hit = true; t.fraction = f; t.end_pos = e; t.normal = n;
        return t;
    };
    return p;
}
} // namespace arctic::grenades