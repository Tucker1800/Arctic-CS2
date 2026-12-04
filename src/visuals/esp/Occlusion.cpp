#include "src/visuals/esp/Occlusion.hpp"
#include "src/visuals/esp/BspTrace.hpp"
#include "src/memory/LocalMemory.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {
using aim_core::Vec3;
struct Capsule { Vec3 a, b; float radius; };

float Dot(Vec3 a, Vec3 b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
Vec3 Sub(Vec3 a, Vec3 b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }

float SegmentDistanceSq(Vec3 p1, Vec3 q1, Vec3 p2, Vec3 q2) {
    const Vec3 d1 = Sub(q1,p1), d2 = Sub(q2,p2), r = Sub(p1,p2);
    const float a = Dot(d1,d1), e = Dot(d2,d2), f = Dot(d2,r);
    float s = 0.f, t = 0.f;
    if (a <= 1e-6f && e <= 1e-6f) return Dot(r,r);
    if (a <= 1e-6f) { t = std::clamp(f/e, 0.f, 1.f); }
    else {
        const float c = Dot(d1,r);
        if (e <= 1e-6f) { s = std::clamp(-c/a, 0.f, 1.f); }
        else {
            const float b = Dot(d1,d2), denom = a*e - b*b;
            s = denom != 0.f ? std::clamp((b*f - c*e)/denom, 0.f, 1.f) : 0.f;
            t = (b*s + f)/e;
            if (t < 0.f) { t = 0.f; s = std::clamp(-c/a, 0.f, 1.f); }
            else if (t > 1.f) { t = 1.f; s = std::clamp((b - c)/a, 0.f, 1.f); }
        }
    }
    const Vec3 c1{ p1.x + d1.x*s, p1.y + d1.y*s, p1.z + d1.z*s };
    const Vec3 c2{ p2.x + d2.x*t, p2.y + d2.y*t, p2.z + d2.z*t };
    const Vec3 d = Sub(c1,c2);
    return Dot(d,d);
}

struct Off { uintptr_t scene, origin, view, list, localG; bool ok; };

// Entities that are not pawns still expose something at m_pGameSceneNode; if it
// is a small non-pointer the deref faults on every tick.
inline bool Plausible(uintptr_t v) { return v > 0x10000 && v < 0x7FFFFFFFFFFF && (v & 3) == 0; }

Off offsetsOf() {
    Off o{};
    const auto s = runtime_offsets::Current();
    if (!s) return o;
    o.scene = s->OptionalField("C_BaseEntity::m_pGameSceneNode");
    o.origin = s->OptionalField("CGameSceneNode::m_vecAbsOrigin");
    o.view = s->OptionalField("C_BaseModelEntity::m_vecViewOffset");
    // Global() returns an offset from client.dll; resolve it here so no caller can
    // forget the module base. BlockedByBodies used to read the raw offset as an
    // address, faulting on 0x27145B0 (the dwEntityList offset) every tick.
    o.list = s->client ? s->client + s->Global("dwEntityList") : 0;
    o.localG = s->client ? s->client + s->Global("dwLocalPlayerPawn") : 0;
    o.ok = o.scene && o.origin && o.view && o.list && o.localG;
    return o;
}

uintptr_t Resolve(uintptr_t list, std::uint32_t handle) {
    if (!list || !handle || handle == 0xffffffffu) return 0;
    const unsigned index = handle & 0x7fffu;
    uintptr_t chunk = 0, entity = 0;
    if (local_memory::Read(list + 16 + 8 * (index >> 9), &chunk, sizeof(chunk)) && chunk)
        local_memory::Read(chunk + 112 * (index & 511), &entity, sizeof(entity));
    return entity;
}

bool BlockedByBodies(Vec3 eye, Vec3 point, const Off& o, uintptr_t local, uintptr_t ignore) {
    uintptr_t list = 0;
    if (!local_memory::Read(o.list, &list, sizeof(list)) || !list) return false;
    for (int i = 1; i < 64; ++i) {
        uintptr_t chunk = 0, entity = 0;
        if (!local_memory::Read(list + 16 + 8 * (i >> 9), &chunk, sizeof(chunk)) || !chunk) continue;
        if (!local_memory::Read(chunk + 112 * (i & 511), &entity, sizeof(entity)) || !entity) continue;
        if (!Plausible(entity)) continue;
        if (entity == local || entity == ignore) continue;

        uintptr_t node = 0;
        Vec3 feet{};
        if (!local_memory::Read(entity + o.scene, &node, sizeof(node)) || !Plausible(node)) continue;
        if (!local_memory::Read(node + o.origin, &feet, sizeof(feet)) || !aim_core::Finite(feet)) continue;

        const Capsule body{ feet, {feet.x, feet.y, feet.z + 68.f}, 17.f };
        if (SegmentDistanceSq(eye, point, body.a, body.b) < body.radius * body.radius) return true;
    }
    return false;
}
} // namespace

namespace {
// One tick of visibility per handle. Fixed size so the aim loop never allocates.
constexpr int kCacheSlots = 96;
struct Slot { std::uint64_t handle = 0; bool visible = true; bool used = false; };
Slot cache[kCacheSlots];
int cacheTick = 0;

Slot& slotFor(std::uint64_t handle) {
    return cache[handle % kCacheSlots];
}
} // namespace

namespace occlusion {
void Invalidate() { for (auto& slot : cache) slot.used = false; }
void ResetCache() { ++cacheTick; for (auto& slot : cache) slot.used = false; }

bool Visible(Vec3 eye, Vec3 point, std::uint64_t ignoreHandle) {
    if (!aim_core::Finite(eye) || !aim_core::Finite(point)) return true;
    if (bsp_trace::Blocked(eye, point)) return false;
    const Off o = offsetsOf();
    if (!o.ok) return true;
    uintptr_t local = 0;
    if (!local_memory::Read(o.localG, &local, sizeof(local)) || !local) return true;
    return !BlockedByBodies(eye, point, o, local, uintptr_t(ignoreHandle));
}

bool VisibleFromLocal(std::uint64_t targetHandle) {
    if (targetHandle) {
        Slot& slot = slotFor(targetHandle);
        if (slot.used && slot.handle == targetHandle) return slot.visible;
    }

    bool result = true;
    const auto snap = runtime_offsets::Current();
    const Off o = offsetsOf();
    uintptr_t list = 0, local = 0;
    uintptr_t target = 0;
    uintptr_t ln = 0, tn = 0;
    aim_core::Vec3 eye{}, point{}, vo{};

    if (!snap || !o.ok) goto done;
    if (!local_memory::Read(o.list, &list, sizeof(list)) || !list) goto done;
    if (!local_memory::Read(o.localG, &local, sizeof(local)) || !local) goto done;
    target = Resolve(list, std::uint32_t(targetHandle));
    if (!target) goto done;
    if (!local_memory::Read(local + o.scene, &ln, sizeof(ln)) || !Plausible(ln)) goto done;
    if (!local_memory::Read(target + o.scene, &tn, sizeof(tn)) || !Plausible(tn)) goto done;
    if (!local_memory::Read(ln + o.origin, &eye, sizeof(eye))) goto done;
    if (!local_memory::Read(tn + o.origin, &point, sizeof(point))) goto done;
    if (!local_memory::Read(local + o.view, &vo, sizeof(vo))) goto done;
    eye.x += vo.x; eye.y += vo.y; eye.z += vo.z;
    if (!aim_core::Finite(eye) || !aim_core::Finite(point)) goto done;

    result = !bsp_trace::Blocked(eye, point) && !BlockedByBodies(eye, point, o, local, target);

done:
    if (targetHandle) {
        Slot& slot = slotFor(targetHandle);
        slot.handle = targetHandle;
        slot.visible = result;
        slot.used = true;
    }
    return result;
}
} // namespace occlusion
