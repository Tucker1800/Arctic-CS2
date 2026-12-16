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
#include <algorithm>
#include <fstream>
#include "src/visuals/esp/BspTrace.hpp"
#include <algorithm>

namespace arctic::grenades {

inline bool EngineHull(const Vec3& from, const Vec3& to, float radius,
                       Vec3& end, Vec3& normal, float& fraction) {
    if (!bsp_trace::Ready() || !from.finite() || !to.finite()) return false;
    const auto toAim = [](const Vec3& v) { return aim_core::Vec3{ v.x, v.y, v.z }; };
    const Vec3 seg = to - from;
    const float len = seg.length();
    if (!(len > 0.01f)) return false;
    // If the start is already inside a solid leaf the sim would burn every
    // contact on tick one, so pass the segment through untouched.
    const bool startSolid = bsp_trace::LeafSolid(toAim(from));
    { static int dbg = 0; if ((dbg++ % 300) == 0) { try { std::ofstream lg("C:/Users/Owner/Documents/Cheating/Arctic-CS2/bspdiag.txt", std::ios::app); lg << "ready=1 startSolid=" << startSolid << " len=" << len << "\n"; } catch (...) {} } }
    if (startSolid) return false;
    const int steps = std::clamp(int(len * 0.5f), 8, 160);
    float hit_t = -1.0f, prev_t = 0.0f;
    for (int i = 1; i <= steps; ++i) {
        const float t = float(i) / float(steps);
        if (!bsp_trace::LeafSolid(toAim(from + seg * t))) { prev_t = t; continue; }
        float lo = prev_t, hi = t;
        for (int b = 0; b < 7; ++b) {
            const float mid = (lo + hi) * 0.5f;
            if (bsp_trace::LeafSolid(toAim(from + seg * mid))) hi = mid; else lo = mid;
        }
        hit_t = hi;
        break;
    }
    if (hit_t < 0.0f || hit_t * len < 1.0f) return false;
    const Vec3 contact = from + seg * hit_t;
    const Vec3 dir = seg * (1.0f / len);
    constexpr float probe = 1.5f;
    const Vec3 axes[3] = {{1,0,0},{0,1,0},{0,0,1}};
    Vec3 best{};
    float best_score = 0.0f;
    for (const Vec3 axis : axes) {
        const bool pos = bsp_trace::LeafSolid(toAim(contact + axis * probe));
        const bool neg = bsp_trace::LeafSolid(toAim(contact - axis * probe));
        const float score = float(pos) + float(neg);
        if (score <= 0.0f || score <= best_score) continue;
        best_score = score;
        best = pos && !neg ? axis * -1.0f : neg && !pos ? axis : dir * -1.0f;
    }
    if (best.length_sq() < 0.5f) best = dir * -1.0f;
    normal = best;
    end = contact - dir * std::min(radius, hit_t * len);
    fraction = hit_t;
    return true;
}

inline bool EngineTraceReady() {
    return bsp_trace::Ready();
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
