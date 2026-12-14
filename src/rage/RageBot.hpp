#pragma once
#include <filesystem>
#include "src/paths/ArcticPaths.hpp"
#include "src/rage/RageSettings.hpp"
#include "src/memory/LocalMemory.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "src/runtime/DiagnosticMode.hpp"
#include "src/visuals/esp/Occlusion.hpp"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <string>
#include <vector>
#include "RageFeatures.hpp"

namespace rage {

// ---------------------------------------------------------------------------
// Rules this file follows, each one earned the hard way:
//   * no anonymous namespace: state is inline globals, so the menu and the tick
//     share one g_status instead of one copy per translation unit.
//   * entity list slots 1..64 are CONTROLLERS, not pawns. The pawn is
//     resolved through CCSPlayerController::m_hPlayerPawn - the same walk the
//     working ESP uses.
//   * the entity-list chunk entry size is detected, not assumed. The working
//     ESP uses 0x70 (112), so it is tried first; 0x78/0x80 stay as fallbacks.
//   * firing / scoping / stopping use real input injection (SendInput), not the
//     dwForce* memory cells: the triggerbot in this same build fires through
//     SendInput and works, while the force cells never registered a shot.
//   * the AIM owns dwViewAngles (your camera tracks the target). ANTI-AIM
//     writes m_angEyeAngles on your own pawn - but only from the frame hook at
//     render start, because the game overwrites that field every usercmd and a
//     worker-thread write loses the race every time.
//   * the menu pauses rage completely: injected clicks were landing on menu
//     widgets and toggling them at 50 Hz, which looked like the menu
//     glitching out.
//   * occlusion can adjust a shot but never veto one without the wallbang
//     option, and the relaxed solve pass drops thresholds rather than nothing.
//   * __try lives in leaf functions only (MSVC C2712).
// ---------------------------------------------------------------------------

constexpr float kPi = 3.14159265358979323846f;
constexpr float kDeg = kPi / 180.f;
constexpr float kRad = 180.f / kPi;

// Below this horizontal speed (units/s; run speed is ~250) a rifle shot is
// accurate, so autostop holds fire until the counter-strafe gets under it.
constexpr float kStopSpeed = 60.f;

inline const std::filesystem::path kDiagPath = arctic::paths::DataFile(L"rage-diag.txt");

struct Vec3 {
    float x, y, z;
};

inline Vec3 Add(const Vec3& a, const Vec3& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
inline Vec3 Sub(const Vec3& a, const Vec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline Vec3 Mul(const Vec3& a, float s) {
    return {a.x * s, a.y * s, a.z * s};
}
inline float Dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline float Len(const Vec3& a) {
    return std::sqrt(Dot(a, a));
}
inline float Dist(const Vec3& a, const Vec3& b) {
    return Len(Sub(a, b));
}
inline Vec3 Cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline Vec3 Norm(const Vec3& a) {
    const float len = Len(a);
    return len > 1e-6f ? Mul(a, 1.f / len) : Vec3{0, 0, 0};
}
inline bool Fin(const Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
inline bool Ptr(uintptr_t p) {
    return p >= 0x100000000ULL && p < 0x7FFFFFFFFFFFULL;
}
inline float Wrap180(float a) {
    while (a > 180.f)
        a -= 360.f;
    while (a < -180.f)
        a += 360.f;
    return a;
}
inline void AnglesTo(const Vec3& from, const Vec3& to, float& pitch, float& yaw) {
    const Vec3 d = Sub(to, from);
    const float flat = std::sqrt(d.x * d.x + d.y * d.y);
    pitch = std::atan2(-d.z, flat) * kRad;
    yaw = std::atan2(d.y, d.x) * kRad;
}
inline Vec3 ForwardOf(float pitch, float yaw) {
    const float cp = std::cos(pitch * kDeg), sp = std::sin(pitch * kDeg);
    const float cy = std::cos(yaw * kDeg), sy = std::sin(yaw * kDeg);
    return {cp * cy, cp * sy, -sp};
}

// Verified against the same rig the aimbot and trigger use (their boneIndices
// table: head=6, neck_0=5, spine_2=4, spine_0=2, pelvis=0).
enum Bone : int {
    BonePelvis = 0,
    BoneSpine0 = 2,
    BoneSpine1 = 3,
    BoneSpine2 = 4,
    BoneNeck = 5,
    BoneHead = 6,
    BoneClavicleL = 8,
    BoneClavicleR = 12,
};

// ---------------------------------------------------------------------------
// schema fields, with fallbacks for renamed members
// ---------------------------------------------------------------------------
inline uintptr_t FieldOf(const runtime_offsets::Snapshot& o, std::initializer_list<const char*> names) {
    for (const char* name : names) {
        const uintptr_t f = o.OptionalField(name);
        if (f)
            return f;
    }
    return 0;
}
inline float g_nrB[3]{}, g_nrA[3]{};
inline int g_nrNr = 0, g_nrSvc = 0;
struct Fields {
    uintptr_t scene = 0, origin = 0, view = 0, health = 0, team = 0, armor = 0, scoped = 0, flags = 0, eyeAngles = 0,
              weaponSvc = 0, activeWeapon = 0, itemDef = 0, pawnHandle = 0, velocity = 0, aimPunch = 0, punchCache = 0;

    explicit Fields(const runtime_offsets::Snapshot& o) {
        scene = FieldOf(o, {"C_BaseEntity::m_pGameSceneNode"});
        origin = FieldOf(o, {"CGameSceneNode::m_vecAbsOrigin", "CGameSceneNode::m_vecOrigin"});
        view = FieldOf(o, {"C_BaseModelEntity::m_vecViewOffset", "C_BasePlayerPawn::m_vecViewOffset"});
        health = FieldOf(o, {"C_BaseEntity::m_iHealth"});
        team = FieldOf(o, {"C_BaseEntity::m_iTeamNum"});
        armor = FieldOf(
            o, {"C_CSPlayerPawn::m_ArmorValue", "C_CSPlayerPawnBase::m_ArmorValue", "C_BaseEntity::m_ArmorValue"});
        scoped = FieldOf(o, {"C_CSPlayerPawn::m_bIsScoped", "C_CSPlayerPawnBase::m_bIsScoped"});
        flags = FieldOf(o, {"C_BaseEntity::m_fFlags"});
        eyeAngles = FieldOf(o, {"C_CSPlayerPawn::m_angEyeAngles", "C_CSPlayerPawnBase::m_angEyeAngles"});
        weaponSvc = FieldOf(o, {"C_BasePlayerPawn::m_pWeaponServices", "C_CSPlayerPawnBase::m_pWeaponServices"});
        activeWeapon = FieldOf(o, {"CPlayer_WeaponServices::m_hActiveWeapon"});
        itemDef = FieldOf(o, {"C_EconEntity::m_iItemDefinitionIndex", "C_BasePlayerWeapon::m_iItemDefinitionIndex"});
        pawnHandle = FieldOf(o, {"CCSPlayerController::m_hPlayerPawn", "CBasePlayerController::m_hPlayerPawn"});
        velocity = FieldOf(o, {"C_BaseEntity::m_vecAbsVelocity", "C_BaseEntity::m_vecVelocity"});
        aimPunch = FieldOf(o, {"C_CSPlayerPawn::m_aimPunchAngle", "C_CSPlayerPawnBase::m_aimPunchAngle"});
        punchCache = FieldOf(o, {"C_CSPlayerPawn::m_aimPunchCache", "C_CSPlayerPawnBase::m_aimPunchCache"});
    }
};

// ---------------------------------------------------------------------------
// state
// ---------------------------------------------------------------------------
struct Enemy {
    uintptr_t pawn = 0;
    int index = 0;
    int team = 0;
    int health = 0;
    int armor = 0;
    Vec3 eye{};
    Vec3 origin{};
    uintptr_t bones = 0;
    int boneCount = 0;
    float yaw = 0.f;
};

struct ShotRecord {
    uintptr_t pawn = 0;
    int index = 0;
    int healthBefore = 0;
    unsigned long long firedAt = 0;
};

struct HistorySample {
    Vec3 head{};
    unsigned long long at = 0;
};

struct PlayerState {
    std::array<HistorySample, 32> history{};
    std::size_t writeIndex = 0;
    int bruteIndex = 0;
    int misses = 0;
    unsigned long long missedAt = 0;
};

struct AimPoint {
    Vec3 point{};
    float radius = 0.f;
    std::uint32_t box = 0;
};

struct Solution {
    Enemy* enemy = nullptr;
    Vec3 point{};
    float damage = 0.f;
    float hitchance = 0.f;
    bool wallbang = false;
    float score = 0.f;
};

inline std::vector<Enemy> g_enemies;
inline std::vector<PlayerState> g_states(65);
inline ShotRecord g_pendingShot{};
inline std::atomic<const char*> g_status{"Rage: idle"};
inline std::atomic<float> g_currentYaw{0.f};
inline std::atomic<int> g_targetCount{0};
inline std::atomic<bool> g_holding{false};
inline std::atomic<bool> g_aimActive{false};
inline std::atomic<bool> g_occlusionReady{true};
inline std::atomic<std::uintptr_t> g_stride{0};
inline std::atomic<unsigned> g_ticks{0};

// The real angle the aim produced, kept apart from whatever is written to
// memory. Collect's FOV filter uses it so an anti-aimed view does not
// silently drop targets behind the fake angle.
inline float g_realPitch = 0.f;
inline float g_realYaw = 0.f;
inline bool g_haveReal = false;

// Anti-aim fake angle. Computed on the worker tick, applied on the game
// thread by ApplyVisualFrame() from the frame hook - the game overwrites
// m_angEyeAngles every usercmd, so a worker-thread write never survives to
// render. The frame hook runs after the game's update and before render,
// which is the only window where the write sticks.
inline std::atomic<float> g_fakePitch{0.f};
inline std::atomic<float> g_fakeYaw{0.f};
inline std::atomic<bool> g_fakeValid{false};


// Input pulse state, file-scope so DropInputs() can release everything from
// any early-return path in Tick().
inline bool g_attackDown = false;
inline int g_pressTicks = 0;
inline int g_releaseTicks = 0;
inline bool g_scopeHeld = false;
inline int g_scopeWait = 0;

// The runtime sets this false while the menu is open or the game is unfocused,
// so injected clicks cannot land on menu widgets (that was the "menu glitching")
// and the camera does not spin behind the menu.
inline std::atomic<bool> g_inputAllowed{true};

inline PlayerState& StateOf(int index) {
    if (index < 0 || index >= int(g_states.size()))
        index = 0;
    return g_states[std::size_t(index)];
}

// ---------------------------------------------------------------------------
// entity list: chunk entry size is measured, not assumed
// ---------------------------------------------------------------------------
inline uintptr_t ChunkOf(uintptr_t list, int index) {
    if (!list || index <= 0)
        return 0;
    uintptr_t chunk = 0;
    if (!local_memory::Read(list + 0x10 + sizeof(uintptr_t) * std::size_t(index >> 9), &chunk, sizeof(chunk)))
        return 0;
    if (!Ptr(chunk))
        return 0;
    std::uint8_t probe = 0;
    if (!local_memory::Read(chunk, &probe, 1))
        return 0;
    return chunk;
}

inline uintptr_t PawnAt(uintptr_t list, int index, uintptr_t stride) {
    if (!stride)
        return 0;
    const uintptr_t chunk = ChunkOf(list, index);
    if (!chunk)
        return 0;
    uintptr_t entity = 0;
    const uintptr_t offset = stride * std::size_t(index & 0x1FF);
    if (offset > 0x40000 || chunk > 0x7FFFFFFFFFFFULL - offset)
        return 0;
    if (!local_memory::Read(chunk + offset, &entity, sizeof(entity)))
        return 0;
    return Ptr(entity) ? entity : 0;
}

// Resolves the pawn for a controller slot using the stride under test. Scoring
// the stride against controllers directly read m_iHealth = 0 on every one of
// them, which scored every candidate 0 and cached no stride at all.
inline uintptr_t PawnOfController(uintptr_t list, int index, uintptr_t stride, const Fields& f) {
    if (!list || !stride || !f.pawnHandle)
        return 0;
    const uintptr_t controller = PawnAt(list, index, stride);
    if (!controller)
        return 0;
    std::uint32_t handle = 0;
    if (!local_memory::Read(controller + f.pawnHandle, &handle, sizeof(handle)))
        return 0;
    if (!handle || handle == 0xFFFFFFFFu)
        return 0;
    return PawnAt(list, int(handle & 0x7FFF), stride);
}

inline int ScoreStride(uintptr_t list, uintptr_t stride, const Fields& f) {
    if (!list || !stride || !f.health || !f.team || !f.pawnHandle)
        return 0;
    int score = 0;
    for (int index = 1; index <= 64; ++index) {
        const uintptr_t pawn = PawnOfController(list, index, stride, f);
        if (!pawn)
            continue;
        int hp = 0;
        if (!local_memory::Read(pawn + f.health, &hp, sizeof(hp)))
            continue;
        if (hp <= 0 || hp > 100)
            continue;
        std::uint8_t tm = 0;
        if (!local_memory::Read(pawn + f.team, &tm, sizeof(tm)))
            continue;
        if (tm < 2 || tm > 3)
            continue;
        ++score;
    }
    return score;
}

inline uintptr_t ResolveStride(uintptr_t list, const Fields& f) {
    const uintptr_t cached = g_stride.load(std::memory_order_relaxed);
    if (cached && ScoreStride(list, cached, f) > 0)
        return cached;
    // No live pawns scored at the cached stride. That is normal at the main
    // menu or between rounds - it does not mean the stride broke. Rescan the
    // candidates; if one scores higher than the cached value, take it. If
    // everything scores zero (nobody alive), keep the cached stride: it was
    // validated while players were alive, and Collect reports 0 targets.
    static const uintptr_t candidates[] = {0x70, 0x78, 0x80};
    uintptr_t best = 0;
    int bestScore = 0;
    for (uintptr_t stride : candidates) {
        const int score = ScoreStride(list, stride, f);
        if (score > bestScore) {
            bestScore = score;
            best = stride;
        }
    }
    if (best) {
        g_stride.store(best, std::memory_order_relaxed);
        return best;
    }
    return cached; // nobody alive: keep the previously validated stride
}


inline uintptr_t EntityFromIndex(uintptr_t list, int index) {
    return PawnAt(list, index, g_stride.load(std::memory_order_relaxed));
}

inline uintptr_t EntityList(const runtime_offsets::Snapshot& o) {
    const auto slot = o.globals.find("dwEntityList");
    if (slot == o.globals.end())
        return 0;
    uintptr_t list = 0;
    if (!local_memory::Read(o.client + slot->second, &list, sizeof(list)))
        return 0;
    return Ptr(list) ? list : 0;
}

inline uintptr_t LocalPawn(const runtime_offsets::Snapshot& o) {
    const auto slot = o.globals.find("dwLocalPlayerPawn");
    if (slot == o.globals.end())
        return 0;
    uintptr_t pawn = 0;
    if (!local_memory::Read(o.client + slot->second, &pawn, sizeof(pawn)))
        return 0;
    return Ptr(pawn) ? pawn : 0;
}

// ---------------------------------------------------------------------------
// bones / eye
// ---------------------------------------------------------------------------
inline bool ReadBones(const runtime_offsets::Snapshot& o, uintptr_t pawn, uintptr_t& bones, int& count) {
    const uintptr_t scene = FieldOf(o, {"C_BaseEntity::m_pGameSceneNode"});
    if (!scene)
        return false;
    uintptr_t node = 0;
    if (!local_memory::Read(pawn + scene, &node, sizeof(node)) || !Ptr(node))
        return false;
    const uintptr_t modelState = FieldOf(o, {"CSkeletonInstance::m_modelState"});
    const uintptr_t base = modelState ? modelState : 0x160;
    if (!local_memory::Read(node + base + 0x80, &bones, sizeof(bones)) || !Ptr(bones))
        return false;

    Vec3 probe{};
    if (!local_memory::Read(bones, &probe, sizeof(probe)) || !Fin(probe))
        return false;

    static constexpr uintptr_t countOffsets[] = {0x94, 0x98, 0x1A0, 0x90};
    int found = 0;
    for (uintptr_t offset : countOffsets) {
        std::uint16_t candidate = 0;
        if (!local_memory::Read(node + base + offset, &candidate, sizeof(candidate)))
            continue;
        if (candidate >= 16 && candidate <= 256) {
            found = int(candidate);
            break;
        }
    }
    count = found ? found : 128;
    return true;
}

inline bool BonePos(uintptr_t bones, int count, int index, Vec3& out) {
    if (!bones || index < 0 || index >= count)
        return false;
    return local_memory::Read(bones + std::size_t(index) * 0x20, &out, sizeof(out)) && Fin(out);
}

inline bool EyeOf(const Fields& f, uintptr_t pawn, Vec3& eye) {
    if (!f.scene || !f.origin)
        return false;
    uintptr_t node = 0;
    Vec3 base{};
    if (!local_memory::Read(pawn + f.scene, &node, sizeof(node)) || !Ptr(node))
        return false;
    if (!local_memory::Read(node + f.origin, &base, sizeof(base)) || !Fin(base))
        return false;
    // m_vecViewOffset is a CNetworkViewOffsetVector: the three floats sit
    // behind a 16-byte header, same access pattern as the working aimbot.
    if (f.view) {
        float ox = 0.f, oy = 0.f, oz = 0.f;
        if (local_memory::Read(pawn + f.view + 0x10, &ox, sizeof(ox)) &&
            local_memory::Read(pawn + f.view + 0x18, &oy, sizeof(oy)) &&
            local_memory::Read(pawn + f.view + 0x20, &oz, sizeof(oz)) && std::isfinite(ox) && std::isfinite(oy) &&
            std::isfinite(oz) && std::hypot(ox, oy) <= 32.f && oz >= 16.f && oz <= 80.f) {
            base = Add(base, Vec3{ox, oy, oz});
            eye = base;
            return true;
        }
    }
    base.z += 64.f; // standing eye height, the aimbot's own fallback
    eye = base;
    return true;
}

// ---------------------------------------------------------------------------
// occlusion wrappers (leaf functions, so C2712 cannot fire)
// ---------------------------------------------------------------------------
inline bool OcclusionReady(const Vec3& at, uintptr_t pawn) {
    __try {
        return occlusion::Visible({at.x, at.y, at.z}, {at.x, at.y, at.z}, pawn);
    } __except (local_memory::Filter(GetExceptionCode())) {
        return false;
    }
}

inline bool OcclusionBlocked(const Vec3& from, const Vec3& to, uintptr_t pawn) {
    __try {
        return !occlusion::Visible({from.x, from.y, from.z}, {to.x, to.y, to.z}, pawn);
    } __except (local_memory::Filter(GetExceptionCode())) {
        return false;
    }
}

// ---------------------------------------------------------------------------
// input injection. The dwForce* memory cells never produced a shot on this
// build, while the triggerbot's SendInput path fires reliably - so rage uses the
// same mechanism.
// ---------------------------------------------------------------------------
inline bool GameFocused() {
    const HWND foreground = GetForegroundWindow();
    DWORD pid = 0;
    return foreground && GetWindowThreadProcessId(foreground, &pid) && pid == GetCurrentProcessId();
}

inline bool SendMouse(DWORD flags) {
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = flags;
    return SendInput(1, &input, sizeof(input)) == 1;
}

inline bool SendKey(WORD vk, bool down) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = vk;
    input.ki.dwFlags = down ? 0u : KEYEVENTF_KEYUP;
    return SendInput(1, &input, sizeof(input)) == 1;
}

// Counter-strafe for autostop: while the user holds a movement key, the
// opposite key is injected so momentum cancels. Only keys the user is NOT
// already holding are injected, so a later release can never cut a key the
// user pressed themselves, and a key we injected is never mistaken for the
// user holding it (which would ping-pong W<->S forever).
inline void StopKeys(bool engage) {
    static const WORD inject[4] = {(WORD)'W', (WORD)'A', (WORD)'S', (WORD)'D'}; // key we press
    static const WORD oppose[4] = {(WORD)'S', (WORD)'D', (WORD)'W',
                                   (WORD)'A'}; // key whose hold means "press inject[i]"
    static bool ours[4] = {false, false, false, false};

    if (!engage) {
        for (int i = 0; i < 4; ++i)
            if (ours[i]) {
                SendKey(inject[i], false);
                ours[i] = false;
            }
        return;
    }
    for (int i = 0; i < 4; ++i) {
        // Is the "oppose" key's held state one we created ourselves?
        bool opposeIsOurs = false;
        for (int j = 0; j < 4; ++j)
            if (ours[j] && inject[j] == oppose[i]) {
                opposeIsOurs = true;
                break;
            }
        const bool userHoldsOppose = !opposeIsOurs && (GetAsyncKeyState(oppose[i]) & 0x8000) != 0;
        if (!ours[i]) {
            if (userHoldsOppose && (GetAsyncKeyState(inject[i]) & 0x8000) == 0) {
                if (SendKey(inject[i], true))
                    ours[i] = true;
            }
        } else if (!userHoldsOppose) {
            SendKey(inject[i], false);
            ours[i] = false;
        }
    }
}

inline void DropAttack() {
    if (g_attackDown) {
        SendMouse(MOUSEEVENTF_LEFTUP);
        g_attackDown = false;
    }
    g_pressTicks = 0;
    g_releaseTicks = 0;
}

inline void DropInputs() {
    DropAttack();
    if (g_scopeHeld) {
        SendMouse(MOUSEEVENTF_RIGHTUP);
        g_scopeHeld = false;
    }
    g_scopeWait = 0;
    StopKeys(false);
}

// ---------------------------------------------------------------------------
// damage / hitchance
// ---------------------------------------------------------------------------
inline float WeaponDamage(int index) {
    switch (index) {
    case 1:
        return 63.f;
    case 4:
        return 30.f;
    case 7:
        return 36.f;
    case 8:
        return 28.f;
    case 9:
        return 115.f;
    case 10:
        return 30.f;
    case 13:
        return 30.f;
    case 16:
        return 33.f;
    case 24:
        return 35.f;
    case 25:
        return 26.f;
    case 33:
        return 29.f;
    case 34:
        return 26.f;
    case 38:
        return 35.f;
    case 39:
        return 30.f;
    case 40:
        return 88.f;
    case 60:
        return 33.f;
    case 61:
        return 35.f;
    default:
        return 30.f;
    }
}

// Only these have a scope to toggle; autoscope right-clicks nothing else, or an
// AK would toggle forever because m_bIsScoped never flips.
inline bool ScopedWeapon(int index) {
    return index == 8 || index == 9 || index == 11 || index == 38 || index == 39 || index == 40;
}

inline float HitboxMultiplier(std::uint32_t box) {
    if (box & HitboxHead)
        return 4.0f;
    if (box & HitboxNeck)
        return 3.2f;
    if (box & HitboxChest)
        return 1.15f;
    if (box & HitboxStomach)
        return 1.05f;
    return .85f;
}

inline float EstimateDamage(float base, std::uint32_t box, float distance, bool armor, bool throughWall) {
    float damage = base * HitboxMultiplier(box);
    damage *= std::pow(.985f, distance / 20.f);
    if (armor)
        damage *= .775f;
    if (throughWall)
        damage *= std::max(.1f, settings.wallbangScale);
    return damage;
}

inline float HitChance(const Vec3& eye, const Vec3& centre, float radius, float coneDeg, int samples) {
    const float distance = Dist(eye, centre);
    if (distance < 1.f || coneDeg <= .01f)
        return 100.f;
    if (radius <= 0.f)
        return 0.f;

    float pitch = 0.f, yaw = 0.f;
    AnglesTo(eye, centre, pitch, yaw);
    const Vec3 forward = ForwardOf(pitch, yaw);
    const Vec3 upRef = std::fabs(forward.z) < .98f ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
    const Vec3 right = Norm(Cross(forward, upRef));
    const Vec3 up = Norm(Cross(right, forward));

    std::uint32_t rng = 0x9E3779B9u ^ std::uint32_t(samples * 7919);
    int inside = 0;
    for (int i = 0; i < samples; ++i) {
        rng = rng * 1664525u + 1013904223u;
        const float u = float(rng >> 8) / float(1 << 24);
        rng = rng * 1664525u + 1013904223u;
        const float v = float(rng >> 8) / float(1 << 24);
        const float r = coneDeg * std::sqrt(u);
        const float a = v * 2.f * kPi;
        const Vec3 dir = Norm(Add(forward, Add(Mul(right, std::cos(a) * r * kDeg), Mul(up, std::sin(a) * r * kDeg))));
        if (Dist(Add(eye, Mul(dir, distance)), centre) <= radius)
            ++inside;
    }
    return 100.f * float(inside) / float(samples);
}

// ---------------------------------------------------------------------------
// resolver
// ---------------------------------------------------------------------------
inline bool ModelYaw(uintptr_t bones, int count, float& yaw) {
    Vec3 left{}, right{};
    if (!BonePos(bones, count, BoneClavicleL, left) || !BonePos(bones, count, BoneClavicleR, right))
        return false;
    const Vec3 across = Sub(right, left);
    if (Len(across) < 1.f)
        return false;
    yaw = std::atan2(across.x, -across.y) * kRad;
    return std::isfinite(yaw);
}

inline float ResolvedDelta(const Fields& f, const Enemy& enemy, PlayerState& state) {
    if (!settings.resolver)
        return 0.f;

    float estimate = 0.f;
    bool haveEstimate = false;
    float modelYaw = 0.f;
    if (ModelYaw(enemy.bones, enemy.boneCount, modelYaw) && f.eyeAngles) {
        float angles[3]{};
        if (local_memory::Read(enemy.pawn + f.eyeAngles, angles, sizeof(angles))) {
            estimate = Wrap180(modelYaw - angles[1]);
            haveEstimate = std::isfinite(estimate) && std::fabs(estimate) < settings.desyncLimit + 12.f;
        }
    }

    static constexpr float kBrute[] = {0.f, 29.f, -29.f, 58.f, -58.f};
    if (settings.resolverMode == ResolveBrute)
        return kBrute[state.bruteIndex % 5];
    if (settings.resolverMode == ResolveEstimate)
        return haveEstimate ? estimate : 0.f;
    if (state.misses >= 2)
        return kBrute[state.bruteIndex % 5];
    return haveEstimate ? estimate : kBrute[state.bruteIndex % 5];
}

inline Vec3 ApplyResolver(const Vec3& origin, const Vec3& point, float deltaDeg) {
    if (std::fabs(deltaDeg) < .5f)
        return point;
    const Vec3 rel = Sub(point, origin);
    const float c = std::cos(deltaDeg * kDeg), s = std::sin(deltaDeg * kDeg);
    return Add(origin, Vec3{rel.x * c - rel.y * s, rel.x * s + rel.y * c, rel.z});
}

inline void RecordHistory(Enemy& enemy, PlayerState& state, unsigned long long now) {
    Vec3 head{};
    if (!BonePos(enemy.bones, enemy.boneCount, BoneHead, head))
        return;
    state.history[state.writeIndex % state.history.size()] = HistorySample{head, now};
    ++state.writeIndex;
}

inline bool BacktrackPoint(const PlayerState& state, unsigned long long now, float windowMs, Vec3& out) {
    if (!settings.backtrack || windowMs <= 0.f)
        return false;
    const unsigned long long window = (unsigned long long)windowMs;
    float bestAge = -1.f;
    bool found = false;
    for (const auto& sample : state.history) {
        if (sample.at == 0)
            continue;
        const unsigned long long age = now > sample.at ? now - sample.at : 0;
        if (age > window)
            continue;
        if (float(age) > bestAge) {
            bestAge = float(age);
            out = sample.head;
            found = true;
        }
    }
    return found;
}

// ---------------------------------------------------------------------------
// aim geometry
// ---------------------------------------------------------------------------
inline void CollectAimPoints(const Enemy& enemy, std::vector<AimPoint>& out) {
    out.clear();
    const std::uint32_t mask = EffectiveHitboxes(settings);
    auto add = [&](int bone, float radius, std::uint32_t box) {
        if (!(mask & box))
            return;
        Vec3 pos{};
        if (BonePos(enemy.bones, enemy.boneCount, bone, pos))
            out.push_back(AimPoint{pos, radius, box});
    };
    add(BoneHead, 5.5f, HitboxHead);
    add(BoneNeck, 4.0f, HitboxNeck);
    add(BoneSpine2, 9.0f, HitboxChest);
    add(BoneSpine1, 8.5f, HitboxStomach);
    add(BonePelvis, 8.0f, HitboxPelvis);
}

inline void MultiPoints(const Vec3& eye, const Vec3& centre, float radius, int count, float scale,
                        std::vector<Vec3>& out) {
    out.clear();
    out.push_back(centre);
    if (count <= 1)
        return;
    const Vec3 forward = Norm(Sub(centre, eye));
    const Vec3 upRef = std::fabs(forward.z) < .98f ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
    const Vec3 right = Norm(Cross(forward, upRef));
    const Vec3 up = Norm(Cross(right, forward));
    const float r = radius * std::clamp(scale, .1f, 1.f);
    const int ring = std::clamp(count - 1, 1, 4);
    for (int r2 = 0; r2 < ring; ++r2) {
        const float a = 2.f * kPi * float(r2) / float(ring);
        out.push_back(Add(centre, Add(Mul(right, std::cos(a) * r), Mul(up, std::sin(a) * r))));
    }
}

// ---------------------------------------------------------------------------
// weapon / movement state
// ---------------------------------------------------------------------------
inline int ActiveWeaponEntity(const Fields& f, uintptr_t pawn) {
    if (!f.weaponSvc || !f.activeWeapon)
        return 0;
    uintptr_t svc = 0;
    if (!local_memory::Read(pawn + f.weaponSvc, &svc, sizeof(svc)) || !Ptr(svc))
        return 0;
    std::uint32_t handle = 0;
    if (!local_memory::Read(svc + f.activeWeapon, &handle, sizeof(handle)))
        return 0;
    if (handle == 0xFFFFFFFFu)
        return 0;
    return int(handle & 0x7FFF); // 15-bit CBaseHandle index, same as the ESP resolver
}

inline int WeaponIndex(const runtime_offsets::Snapshot& o, const Fields& f, uintptr_t pawn) {
    const int index_handle = ActiveWeaponEntity(f, pawn);
    if (index_handle <= 0 || !f.itemDef)
        return 0;
    const uintptr_t list = EntityList(o);
    if (!list || !g_stride.load(std::memory_order_relaxed))
        return 0;
    const uintptr_t weapon = EntityFromIndex(list, index_handle);
    if (!weapon)
        return 0;
    int def = 0;
    return local_memory::Read(weapon + f.itemDef, &def, sizeof(def)) ? def : 0;
}

inline bool Scoped(const Fields& f, uintptr_t pawn) {
    if (!f.scoped)
        return false;
    std::uint8_t value = 0;
    return local_memory::Read(pawn + f.scoped, &value, sizeof(value)) && value != 0;
}

inline bool OnGround(const Fields& f, uintptr_t pawn) {
    if (!f.flags)
        return true;
    std::uint32_t flags = 0;
    if (!local_memory::Read(pawn + f.flags, &flags, sizeof(flags)))
        return true;
    return (flags & 1u) != 0;
}

inline float HorizontalSpeed(const Fields& f, uintptr_t pawn) {
    if (!f.velocity || !pawn)
        return 0.f;
    Vec3 v{};
    if (!local_memory::Read(pawn + f.velocity, &v, sizeof(v)) || !Fin(v))
        return 0.f;
    if (std::fabs(v.x) > 4000.f || std::fabs(v.y) > 4000.f)
        return 0.f;
    return std::sqrt(v.x * v.x + v.y * v.y);
}

// ---------------------------------------------------------------------------
// view angles
// ---------------------------------------------------------------------------
// Reads the current aim punch (server recoil). m_pAimPunchServices + 0x70 is
// the block the client camera uses; m_aimPunchAngle is the fallback.

inline void WriteAngles(const runtime_offsets::Snapshot& o, float pitch, float yaw) {
    const auto slot = o.globals.find("dwViewAngles");
    if (slot == o.globals.end())
        return;
    float clamped = pitch;
    if (clamped > 89.f) clamped = 89.f;
    if (clamped < -89.f) clamped = -89.f;
    const float angles[3] = {clamped, yaw, 0.f};
    local_memory::Write(o.client + slot->second, angles, sizeof(angles));
    g_currentYaw.store(yaw, std::memory_order_relaxed);
}

inline void SetRealAngles(const Vec3& eye, const Vec3& point) {
    AnglesTo(eye, point, g_realPitch, g_realYaw);
    g_haveReal = true;
}

inline bool ReadViewAngles(const runtime_offsets::Snapshot& o, float& pitch, float& yaw) {
    const auto slot = o.globals.find("dwViewAngles");
    if (slot == o.globals.end())
        return false;
    float current[3]{};
    if (!local_memory::Read(o.client + slot->second, current, sizeof(current)))
        return false;
    pitch = current[0];
    yaw = current[1];
    return true;
}

// ---------------------------------------------------------------------------
// collect
// ---------------------------------------------------------------------------
inline int Collect(const runtime_offsets::Snapshot& o, const Fields& f, uintptr_t local, int localTeam, const Vec3& eye,
                   float fov, float maxDistanceMetres) {
    g_enemies.clear();
    const uintptr_t list = EntityList(o);
    if (!list || !f.health || !f.team || !f.pawnHandle) {
        g_targetCount.store(0, std::memory_order_relaxed);
        return 0;
    }
    if (!ResolveStride(list, f)) {
        g_targetCount.store(0, std::memory_order_relaxed);
        return 0;
    }

    const unsigned long long now = GetTickCount64();
    const float maxDistance = maxDistanceMetres * 39.37f;
    float currentYaw = 0.f;
    float viewPitch = 0.f;
    if (!ReadViewAngles(o, viewPitch, currentYaw) && g_haveReal)
        currentYaw = g_realYaw;
    if (g_haveReal)
        currentYaw = g_realYaw;

    for (int index = 1; index <= 64; ++index) {
        // Slot 1..64 is a controller; the pawn comes from its handle. This is
        // the same walk the working ESP uses.
        const uintptr_t pawn = PawnOfController(list, index, g_stride.load(std::memory_order_relaxed), f);
        if (!pawn || pawn == local)
            continue;
        int hp = 0;
        if (!local_memory::Read(pawn + f.health, &hp, sizeof(hp)) || hp <= 0 || hp > 100)
            continue;
        std::uint8_t pawnTeam = 0;
        if (!local_memory::Read(pawn + f.team, &pawnTeam, sizeof(pawnTeam)))
            continue;
        if (pawnTeam < 2 || pawnTeam > 3)
            continue;
        if (int(pawnTeam) == localTeam)
            continue;

        Enemy enemy{};
        enemy.pawn = pawn;
        enemy.index = index;
        enemy.team = int(pawnTeam);
        enemy.health = hp;
        if (f.armor)
            local_memory::Read(pawn + f.armor, &enemy.armor, sizeof(enemy.armor));
        if (!ReadBones(o, pawn, enemy.bones, enemy.boneCount))
            continue;
        Vec3 head{};
        if (!BonePos(enemy.bones, enemy.boneCount, BoneHead, head))
            continue;
        if (!EyeOf(f, pawn, enemy.eye))
            continue;
        enemy.origin = Sub(head, Vec3{0, 0, 6.f});

        if (fov < 179.5f) {
            float pitch = 0.f, yaw = 0.f;
            AnglesTo(eye, head, pitch, yaw);
            if (std::fabs(Wrap180(yaw - currentYaw)) > fov)
                continue;
        }
        if (Dist(eye, head) > maxDistance)
            continue;

        PlayerState& state = StateOf(index);
        RecordHistory(enemy, state, now);
        enemy.yaw = ResolvedDelta(f, enemy, state);
        g_enemies.push_back(enemy);
    }
    g_targetCount.store(int(g_enemies.size()), std::memory_order_relaxed);
    return int(g_enemies.size());
}

// ---------------------------------------------------------------------------
// solve
// ---------------------------------------------------------------------------
inline bool SolvePass(const Vec3& eye, float weaponDamage, bool relaxed, Solution& best) {
    const unsigned long long now = GetTickCount64();
    std::vector<AimPoint> points;
    std::vector<Vec3> samples;
    const bool occlusionOn = g_occlusionReady.load(std::memory_order_relaxed);

    for (auto& enemy : g_enemies) {
        PlayerState& state = StateOf(enemy.index);
        CollectAimPoints(enemy, points);
        if (points.empty())
            continue;

        Vec3 backtrack{};
        const bool hasBacktrack = BacktrackPoint(state, now, settings.backtrackMs, backtrack);

        for (const AimPoint& candidate : points) {
            Vec3 centre = ApplyResolver(enemy.origin, candidate.point, enemy.yaw);
            if (candidate.box == HitboxHead && hasBacktrack)
                centre = ApplyResolver(enemy.origin, backtrack, enemy.yaw);

            MultiPoints(eye, centre, candidate.radius, settings.multipoint, settings.multipointScale, samples);

            for (const Vec3& sample : samples) {
                const float distance = Dist(eye, sample);
                bool wallbang = false;
                if (!occlusionOn || !OcclusionBlocked(eye, sample, enemy.pawn)) {
                    // visible, or occlusion unavailable
                } else if (settings.wallbang) {
                    wallbang = true;
                } else {
                    continue;
                }

                const float damage = EstimateDamage(weaponDamage, candidate.box, distance, enemy.armor > 0, wallbang);
                if (!relaxed && damage < settings.minDamage)
                    continue;
                if (relaxed && damage < 1.f)
                    continue;

                const float hitchance = HitChance(eye, sample, candidate.radius, settings.spreadDeg, 48);
                if (!relaxed && hitchance < settings.minHitchance)
                    continue;

                float score = damage * (hitchance / 100.f);
                if (settings.preferHead && candidate.box == HitboxHead)
                    score *= 1.6f;
                if (wallbang)
                    score *= .7f;
                if (best.enemy && score <= best.score)
                    continue;

                best.enemy = &enemy;
                best.point = sample;
                best.damage = damage;
                best.hitchance = hitchance;
                best.wallbang = wallbang;
                best.score = score;
            }
        }
    }
    return best.enemy != nullptr;
}

inline bool Solve(const Vec3& eye, float weaponDamage, Solution& best) {
    best = Solution{};
    if (g_enemies.empty())
        return false;
    if (SolvePass(eye, weaponDamage, false, best))
        return true;
    return SolvePass(eye, weaponDamage, true, best);
}

// ---------------------------------------------------------------------------
// anti-aim
// ---------------------------------------------------------------------------
inline float AntiAimYaw(float baseYaw, const Vec3& eye) {
    float base = baseYaw + 180.f;
    switch (settings.yawBase) {
    case YawView:
        base = baseYaw;
        break;
    case YawLeft:
        base = baseYaw + 90.f;
        break;
    case YawRight:
        base = baseYaw - 90.f;
        break;
    case YawAtTarget: {
        float bestDistance = 1e9f;
        for (const auto& enemy : g_enemies) {
            const float distance = Dist(eye, enemy.eye);
            if (distance >= bestDistance)
                continue;
            float pitch = 0.f, yaw = 0.f;
            AnglesTo(eye, enemy.eye, pitch, yaw);
            base = yaw + 180.f;
            bestDistance = distance;
        }
        break;
    }
    default:
        break;
    }

    base += settings.yawOffset;
    if (settings.jitterRange > 0.f) {
        const float phase = float(GetTickCount64() % 2000) / 2000.f * 2.f * kPi;
        base += std::sin(phase) * settings.jitterRange;
    }
    return Wrap180(base);
}

// Worker-side: computes the fake angle from the live camera and stores it in
// atomics. Does NOT touch memory - the game overwrites m_angEyeAngles every
// usercmd, so only the frame hook's render-start write survives.
inline void ComputeAntiAim(const runtime_offsets::Snapshot& o, const Vec3& eye) {
    if (!settings.antiAim) {
        g_fakeValid.store(false, std::memory_order_relaxed);
        return;
    }

    float camPitch = 0.f;
    float camYaw = 0.f;
    if (!ReadViewAngles(o, camPitch, camYaw)) {
        if (!g_haveReal)
            return;
        camPitch = g_realPitch;
        camYaw = g_realYaw;
    }

    float pitch = camPitch;
    switch (settings.pitchMode) {
    case PitchDown:
        pitch = settings.pitchValue;
        break;
    case PitchUp:
        pitch = -settings.pitchValue;
        break;
    case PitchZero:
        pitch = 0.f;
        break;
    case PitchFake:
        pitch = 89.f;
        break;
    default:
        break;
    }

    g_fakePitch.store(pitch, std::memory_order_relaxed);
    g_fakeYaw.store(AntiAimYaw(camYaw, eye), std::memory_order_relaxed);
    g_fakeValid.store(true, std::memory_order_relaxed);
}

// Game-thread, called from the frame hook at render start. This is the only
// window where m_angEyeAngles survives: after the game's own update, before
// render. Also applies visual no-recoil in the same window.
// Saved real camera angles captured at the top of CreateMove, restored once the
// command has been built so the local first-person view never adopts the fake.





// Runs at render start. Visual no recoil subtracts the incremental punch from
// the camera; anti-aim writes m_angEyeAngles so the local third-person model
// shows the fake angle. dwViewAngles is never set to a fake angle here.

// True when a feature needs the frame-stage hook to be installed even if no
// other feature (skins, radar, night mode) asked for it.
// Applies no-recoil and antiaim to the usercmd view angles. Called from the
// CreateMove detour after the movement work, so these reach the server rather
// than only the local camera.
// Locates the view-angle pair inside the outgoing usercmd. The game builds the
// command from the camera angles, so the pair that matches the camera is the one
// the server reads. Cached once and re-validated each call.
// Finds the outgoing view-angle pair. Cached after a successful match and
// re-validated every call. 1-degree tolerance because the command is rebuilt
// from the camera and may be a fraction off.


// Writes the OUTGOING usercmd only. Anti-aim is suppressed while aiming or
// firing so bullets follow the aim; no recoil subtracts the punch so the shot
// lands on the crosshair. The camera is restored separately.

















// True only when AA should own the outgoing angles. Suspended while aiming or
// firing so the shot follows the aim rather than the fake.


// CreateMove begins here, before the game builds the usercmd.
// No recoil is applied exactly once, incrementally, on the real view angles.
// Correcting in two places (camera and command) is what made the aim sink.


// Temporarily puts the fake on the input angles so the game builds the usercmd
// from it. RestoreLocalView puts the real angle back before render.


// Returns the camera to the real angle after original(). This is what keeps AA
// invisible in first person.




// Verified offset only: the schema field first, then a scan that must match the
// real camera. No hard-coded fallback, so a wrong layout cannot corrupt the
// camera. Returns 0 when the angles cannot be located.


// Covers builds where original() does not build the command from dwViewAngles:
// if the command still holds the real angle, replace it with the fake. If the
// pre-command write already carried the fake through, this finds nothing and
// does nothing.




// The fake owns the outgoing command only when we are not aiming or firing.


// CreateMove start. Recoil is corrected once, incrementally, on the real view
// angles. Correcting in the camera and again in the command is what sank the aim.


// Puts the fake on the input angles so the game builds the command from it.


// Restores the real camera after original(). This is what keeps AA invisible.


// Render start: the networked eye angle is what third person and other clients
// see. The camera is untouched here.


// Mirrors the GAMESNEEZE-style path: many builds store a QAngle* in the
// command rather than inline floats. Scan the header for a pointer whose
// pointee equals the real camera angles.


// Fallback for builds that keep the angles inline in the command.


// Only rewrites the command when it still holds the real angle. If the fake
// already propagated via ApplyPreCommandAngles, this finds nothing and leaves it.







































inline bool NeedsInputHook() { return settings.antiAim || settings.aaAlwaysOn || settings.noRecoil || settings.noSpread; }
;

// Auto scope runs from the frame hook, so it works while idle. Holding the
// right button latches the scope; it is released by DropInputs on stop.



;

// Auto scope runs from the frame hook, so it works while idle. Holding the
// right button latches the scope; it is released by DropInputs on stop.





// ---------------------------------------------------------------------------
// shot bookkeeping
// ---------------------------------------------------------------------------
inline float g_savedPitch = 0.f, g_savedYaw = 0.f;
inline bool g_savedValid = false;

inline bool ReadPunch(const runtime_offsets::Snapshot& o, uintptr_t local, float out[2]) {
    out[0] = out[1] = 0.f;
    if (!local) return false;
    const auto ok = [](float a, float b) {
        return std::isfinite(a) && std::isfinite(b) && std::fabs(a) < 45.f && std::fabs(b) < 60.f;
    };
    for (const char* n : {"C_CSPlayerPawn::m_pAimPunchServices", "C_CSPlayerPawnBase::m_pAimPunchServices"}) {
        const auto off = o.OptionalField(n);
        uintptr_t svc = 0;
        if (!off || !local_memory::Read(local + off, &svc, sizeof(svc)) || !Ptr(svc)) continue;
        float v[2]{};
        if (local_memory::Read(svc + 0x70, v, sizeof(v)) && ok(v[0], v[1])) { out[0] = v[0]; out[1] = v[1]; return true; }
    }
    for (const char* n : {"C_CSPlayerPawn::m_aimPunchAngle", "C_CSPlayerPawnBase::m_aimPunchAngle"}) {
        const auto off = o.OptionalField(n);
        if (!off) continue;
        float v[3]{};
        if (local_memory::Read(local + off, v, sizeof(v)) && ok(v[0], v[1])) { out[0] = v[0]; out[1] = v[1]; return true; }
    }
    return false;
}

inline void NoSpreadWrite(const runtime_offsets::Snapshot& o, uintptr_t local) {
    const Fields f(o);
    const int handle = ActiveWeaponEntity(f, local);
    if (handle <= 0) return;
    const uintptr_t list = EntityList(o);
    if (!list) return;
    const uintptr_t weapon = EntityFromIndex(list, handle);
    if (!weapon) return;
    const float zero = 0.f;
    for (const char* n : {"C_CSWeaponBase::m_fAccuracyPenalty", "C_CSWeaponBaseGun::m_fAccuracyPenalty",
                          "C_BasePlayerWeapon::m_fAccuracyPenalty", "C_CSWeaponBase::m_flSpread",
                          "C_CSWeaponBaseGun::m_flSpread", "C_CSWeaponBase::m_fSpread"}) {
        const auto off = o.OptionalField(n);
        if (off) local_memory::Write(weapon + off, &zero, sizeof(zero));
    }
}

inline bool AaActiveNow() {
    if (!(settings.antiAim || settings.aaAlwaysOn)) return false;
    if (!g_inputAllowed.load(std::memory_order_relaxed)) return false;
    if (!g_inputAllowed.load(std::memory_order_relaxed)) return false;
    if (!g_fakeValid.load(std::memory_order_relaxed)) return false;
    if (g_aimActive.load(std::memory_order_relaxed)) return false;
    if (g_holding.load(std::memory_order_relaxed)) return false;
    if (g_pendingShot.pawn && (GetTickCount64() - g_pendingShot.firedAt) < 250) return false;
    return true;
}

inline void BeforeCommand() {
    const auto o = runtime_offsets::Current();
    if (!o || !o->client) return;
    const auto va = o->globals.find("dwViewAngles");
    if (va == o->globals.end() || !va->second) return;
    float a[3]{};
    if (!local_memory::Read(o->client + va->second, a, sizeof(a))) return;
    if (!(a[0] > -91.f && a[0] < 91.f && a[1] > -361.f && a[1] < 361.f)) return;
    g_savedPitch = a[0];
    g_savedYaw = a[1];
    g_savedValid = true;
    if (settings.noSpread) {
        const uintptr_t local = LocalPawn(*o);
        if (local) NoSpreadWrite(*o, local);
    }
}

inline void ApplyPreCommandAngles() {
    if (!AaActiveNow() || !g_savedValid) return;
    const auto o = runtime_offsets::Current();
    if (!o || !o->client) return;
    const auto va = o->globals.find("dwViewAngles");
    if (va == o->globals.end() || !va->second) return;
    const float fake[3] = {g_fakePitch.load(std::memory_order_relaxed),
                           g_fakeYaw.load(std::memory_order_relaxed), 0.f};
    local_memory::Write(o->client + va->second, fake, sizeof(fake));
}

inline void RestoreLocalView() {
    if (!g_savedValid || !(settings.antiAim || settings.aaAlwaysOn)) return;
    const auto o = runtime_offsets::Current();
    if (!o || !o->client) return;
    const auto va = o->globals.find("dwViewAngles");
    if (va == o->globals.end() || !va->second) return;
    const float real[3] = {g_savedPitch, g_savedYaw, 0.f};
    local_memory::Write(o->client + va->second, real, sizeof(real));
}

// Defined BEFORE ApplyVisualFrame so the call inside it resolves.
inline void AutoscopeTick() {
    const auto o = runtime_offsets::Current();
    if (!o || !o->client) return;
    if (!settings.autoscope) {
        if (g_scopeHeld) { SendMouse(MOUSEEVENTF_RIGHTUP); g_scopeHeld = false; }
        return;
    }
    if (!g_inputAllowed.load(std::memory_order_relaxed) || !GameFocused()) return;
    const Fields f(*o);
    const uintptr_t local = LocalPawn(*o);
    if (!local) return;
    const int weapon = WeaponIndex(*o, f, local);
    if (!ScopedWeapon(weapon)) {
        if (g_scopeHeld) { SendMouse(MOUSEEVENTF_RIGHTUP); g_scopeHeld = false; }
        return;
    }
    if (!g_scopeHeld) {
        SendMouse(MOUSEEVENTF_RIGHTDOWN);
        g_scopeHeld = true;
    }
}

inline void ApplyVisualFrame() {
    const auto o = runtime_offsets::Current();
    if (!o || !o->client) return;
    const Fields f(*o);
    const uintptr_t local = LocalPawn(*o);
    if (!local) return;

    // Build the fake here every frame. Tick can early-return before
    // ComputeAntiAim, which left aaValid=0 and made AA look dead.
    if (settings.antiAim || settings.aaAlwaysOn) {
        float cp = 0.f, cy = 0.f;
        bool have = ReadViewAngles(*o, cp, cy);
        if (!have && g_haveReal) { cp = g_realPitch; cy = g_realYaw; have = true; }
        if (have) {
            Vec3 eye{};
            if (!EyeOf(f, local, eye)) eye = Vec3{0.f, 0.f, 0.f};
            float fp = cp;
            switch (settings.pitchMode) {
            case PitchDown: fp = settings.pitchValue; break;
            case PitchUp: fp = -settings.pitchValue; break;
            case PitchZero: fp = 0.f; break;
            case PitchFake: fp = 89.f; break;
            default: break;
            }
            g_fakePitch.store(fp, std::memory_order_relaxed);
            g_fakeYaw.store(AntiAimYaw(cy, eye), std::memory_order_relaxed);
            g_fakeValid.store(true, std::memory_order_relaxed);
        }
    }

    // Visual no recoil: zero the punch on the pawn. The usercmd view angles are
    // untouched, so bullet direction is unchanged.
    if (settings.noRecoil) {
        for (const char* n : {"C_CSPlayerPawn::m_aimPunchAngle", "C_CSPlayerPawnBase::m_aimPunchAngle"}) {
            const auto off = o->OptionalField(n);
            if (!off) continue;
            const float z[3]{0.f, 0.f, 0.f};
            local_memory::Write(local + off, z, sizeof(z));
        }
        for (const char* n : {"C_CSPlayerPawn::m_pAimPunchServices", "C_CSPlayerPawnBase::m_pAimPunchServices"}) {
            const auto off = o->OptionalField(n);
            uintptr_t svc = 0;
            if (!off || !local_memory::Read(local + off, &svc, sizeof(svc)) || !Ptr(svc)) continue;
            const float z[2]{0.f, 0.f};
            local_memory::Write(svc + 0x70, z, sizeof(z));
        }
    }

    // YAW ONLY on the model. A large eye-angle pitch folds and culls the head
    // mesh, which was the "half missing" body. The command still carries the
    // full fake pitch for other players.
    const bool aa = (settings.antiAim || settings.aaAlwaysOn) && g_fakeValid.load(std::memory_order_relaxed);
    if (aa && f.eyeAngles) {
        const float realPitch = g_haveReal ? g_realPitch : 0.f;
        const float fake[3] = {realPitch, g_fakeYaw.load(std::memory_order_relaxed), 0.f};
        local_memory::Write(local + f.eyeAngles, fake, sizeof(fake));
    }

    if (settings.autoscope) AutoscopeTick();
}

inline uintptr_t CmdAnglesPointer(uintptr_t command, float pitch, float yaw) {
    const auto point = [&](uintptr_t p) {
        float v[2]{};
        if (!local_memory::Read(p, v, sizeof(v))) return false;
        return std::isfinite(v[0]) && std::isfinite(v[1]) &&
               std::fabs(v[0] - pitch) < 1.f && std::fabs(Wrap180(v[1] - yaw)) < 1.f;
    };
    for (uintptr_t off = 0; off + sizeof(uintptr_t) <= 0x200; off += 8) {
        uintptr_t p = 0;
        if (!local_memory::Read(command + off, &p, sizeof(p)) || !Ptr(p)) continue;
        if (point(p)) return p;
    }
    return 0;
}

inline uintptr_t CmdInlineAnglesOffset(uintptr_t command, float pitch, float yaw) {
    static uintptr_t cached = 0;
    const auto match = [&](uintptr_t off) {
        float v[2]{};
        if (!local_memory::Read(command + off, v, sizeof(v))) return false;
        if (!std::isfinite(v[0]) || !std::isfinite(v[1])) return false;
        return std::fabs(v[0] - pitch) < 1.f && std::fabs(Wrap180(v[1] - yaw)) < 1.f;
    };
    if (cached && match(cached)) return cached;
    for (uintptr_t off = 0x40; off + 8 <= 0x1000; off += 4) {
        if (match(off)) { cached = off; return cached; }
    }
    cached = 0;
    return 0;
}

// Visual recoil removal. The view setup angle is what the camera renders with,
// so the punch is cancelled here and nowhere else. The command keeps its own
// compensation for the bullet, so the shot is still corrected.
inline void ApplyViewSetupRecoil(uintptr_t setup) {
    static unsigned long calls = 0;
    if (!setup || !settings.noRecoil) return;
    const auto o = runtime_offsets::Current();
    if (!o || !o->client) return;
    const uintptr_t local = LocalPawn(*o);
    if (!local) return;
    const auto off = o->OptionalField("C_CSPlayerPawn::m_pAimPunchServices");
    uintptr_t svc = 0;
    float punch[2]{};
    if (!off || !local_memory::Read(local + off, &svc, sizeof(svc)) || !Ptr(svc)) return;
    if (!local_memory::Read(svc + 0x70, punch, sizeof(punch))) return;
    if (punch[0] == 0.f && punch[1] == 0.f) return;
    float ang[3]{};
    if (!local_memory::Read(setup + 0x4b8, ang, sizeof(ang))) return;
    if (!std::isfinite(ang[0]) || !std::isfinite(ang[1])) return;
    const bool plausible = ang[0] > -91.f && ang[0] < 91.f && ang[1] > -361.f && ang[1] < 361.f;
    if (++calls < 40) {
        char path[MAX_PATH]{};
        GetTempPathA(MAX_PATH, path);
        lstrcatA(path, "arctic_ov.log");
        FILE* f = nullptr;
        if (fopen_s(&f, path, "a") == 0 && f) {
            fprintf(f, "ov ok=%d punch=%.2f,%.2f setup=%.2f,%.2f\n", plausible ? 1 : 0, punch[0], punch[1], ang[0], ang[1]);
            fclose(f);
        }
    }
    if (!plausible) return;
    float p = ang[0] - punch[0];
    if (p > 89.f) p = 89.f;
    if (p < -89.f) p = -89.f;
    ang[1] = Wrap180(ang[1] - punch[1]);
    ang[0] = p;
    local_memory::Write(setup + 0x4b8, ang, sizeof(ang));
}

inline void CompensateRecoil(uintptr_t command) {
    static float lastPunch[2]{};
    if (!settings.noRecoil || !command) { lastPunch[0] = lastPunch[1] = 0.f; return; }
    const auto o = runtime_offsets::Current();
    if (!o || !o->client) return;
    const uintptr_t local = LocalPawn(*o);
    if (!local) return;
    const auto off = o->OptionalField("C_CSPlayerPawn::m_pAimPunchServices");
    uintptr_t svc = 0;
    float punch[2]{};
    if (!off || !local_memory::Read(local + off, &svc, sizeof(svc)) || !Ptr(svc)) return;
    if (!local_memory::Read(svc + 0x70, punch, sizeof(punch))) return;
    if (!std::isfinite(punch[0]) || !std::isfinite(punch[1])) return;
    const float dp = punch[0] - lastPunch[0];
    const float dy = Wrap180(punch[1] - lastPunch[1]);
    lastPunch[0] = punch[0];
    lastPunch[1] = punch[1];
    if (dp == 0.f && dy == 0.f) return;
    float ang[2]{};
    if (!local_memory::Read(command + 0x688, ang, sizeof(ang))) return;
    if (!std::isfinite(ang[0]) || !std::isfinite(ang[1])) return;
    float p = ang[0] - dp;
    if (p > 89.f) p = 89.f;
    if (p < -89.f) p = -89.f;
    const float y = Wrap180(ang[1] - dy);
    local_memory::Write(command + 0x688, &p, sizeof(p));
    local_memory::Write(command + 0x68c, &y, sizeof(y));
}
inline void ApplyCommandAngles(uintptr_t command) {
    try {
        if (!AaActiveNow() || !g_savedValid) return;
        const float fake[3] = {g_fakePitch.load(std::memory_order_relaxed),
                               g_fakeYaw.load(std::memory_order_relaxed), 0.f};
        const uintptr_t ptr = CmdAnglesPointer(command, g_savedPitch, g_savedYaw);
        if (ptr) { local_memory::Write(ptr, fake, sizeof(float) * 2); return; }
        const uintptr_t off = CmdInlineAnglesOffset(command, g_savedPitch, g_savedYaw);
        if (off) local_memory::Write(command + off, fake, sizeof(float) * 2);
    } catch (...) {}
}

// RAII: saves angles + applies the pre-fake, then writes the command and
// restores the camera. Wrapping original() makes this work on any detour.
struct CommandScope {
    uintptr_t command;
    explicit CommandScope(uintptr_t c) : command(c) {
        BeforeCommand();
        ApplyPreCommandAngles();
    }
    ~CommandScope() {
        ApplyCommandAngles(command);
        RestoreLocalView();
    }
    CommandScope(const CommandScope&) = delete;
    CommandScope& operator=(const CommandScope&) = delete;
};

inline bool NeedsFrameHook() {
    return settings.antiAim || settings.aaAlwaysOn || settings.noRecoil || settings.noSpread || settings.autoscope;
}
inline void TrackShotResult(const Fields& f) {
    if (!g_pendingShot.pawn)
        return;
    const unsigned long long now = GetTickCount64();
    if (now - g_pendingShot.firedAt < 60)
        return;

    int current = 0;
    if (!f.health || !local_memory::Read(g_pendingShot.pawn + f.health, &current, sizeof(current))) {
        g_pendingShot = {};
        return;
    }
    if (current >= g_pendingShot.healthBefore) {
        PlayerState& state = StateOf(g_pendingShot.index);
        ++state.bruteIndex;
        ++state.misses;
        state.missedAt = now;
    }
    g_pendingShot = {};
}

// ---------------------------------------------------------------------------
// input
// ---------------------------------------------------------------------------
inline int VkFor(int key) {
    if (key >= ImGuiKey_A && key <= ImGuiKey_Z)
        return 0x41 + (key - int(ImGuiKey_A));
    if (key >= ImGuiKey_0 && key <= ImGuiKey_9)
        return 0x30 + (key - int(ImGuiKey_0));
    if (key >= ImGuiKey_F1 && key <= ImGuiKey_F12)
        return 0x70 + (key - int(ImGuiKey_F1));
    switch (key) {
    case ImGuiKey_MouseLeft:
        return 0x01;
    case ImGuiKey_MouseRight:
        return 0x02;
    case ImGuiKey_MouseMiddle:
        return 0x04;
    case ImGuiKey_MouseX1:
        return 0x05;
    case ImGuiKey_MouseX2:
        return 0x06;
    case ImGuiKey_Space:
        return 0x20;
    case ImGuiKey_Tab:
        return 0x09;
    case ImGuiKey_CapsLock:
        return 0x14;
    case ImGuiKey_LeftShift:
        return 0xA0;
    case ImGuiKey_RightShift:
        return 0xA1;
    case ImGuiKey_LeftCtrl:
        return 0xA2;
    case ImGuiKey_RightCtrl:
        return 0xA3;
    case ImGuiKey_LeftAlt:
        return 0xA4;
    case ImGuiKey_RightAlt:
        return 0xA5;
    default:
        return 0;
    }
}

inline bool KeyDownNow(int key) {
    const int vk = VkFor(key);
    return vk != 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
}

// ---------------------------------------------------------------------------
// diagnostics
// ---------------------------------------------------------------------------
inline void Str(std::string& out, const char* format, ...) {
    char buffer[512];
    va_list args;
    va_start(args, format);
    std::vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    out += buffer;
    out += '\n';
}

inline void Diagnose() {
    std::string out;
    Str(out, "=== rage diagnostic ===");
    const auto o = runtime_offsets::Current();
    if (!o || !o->client) {
        Str(out, "no schema snapshot");
    } else {
        const uintptr_t module = reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll"));
        Str(out, "schema=0x%llX module=0x%llX match=%d", (unsigned long long)o->client, (unsigned long long)module,
            int(o->client == module));

        const Fields f(*o);
        Str(out, "fields: scene=%llu origin=%llu view=%llu hp=%llu team=%llu pawnHandle=%llu",
            (unsigned long long)f.scene, (unsigned long long)f.origin, (unsigned long long)f.view,
            (unsigned long long)f.health, (unsigned long long)f.team, (unsigned long long)f.pawnHandle);
        Str(out, "fields: armor=%llu scoped=%llu flags=%llu eye=%llu itemdef=%llu velocity=%llu",
            (unsigned long long)f.armor, (unsigned long long)f.scoped, (unsigned long long)f.flags,
            (unsigned long long)f.eyeAngles, (unsigned long long)f.itemDef, (unsigned long long)f.velocity);
        Str(out, "fields: aimPunch=%llu punchCache=%llu aaValid=%d fakeYaw=%.1f", (unsigned long long)f.aimPunch,
            (unsigned long long)f.punchCache, int(g_fakeValid.load(std::memory_order_relaxed)),
            double(g_fakeYaw.load(std::memory_order_relaxed)));

        const uintptr_t local = LocalPawn(*o);
        Str(out, "local pawn=0x%llX", (unsigned long long)local);

        Vec3 eye{};
        const bool haveEye = local && EyeOf(f, local, eye);
        Str(out, "eye ok=%d (%.1f, %.1f, %.1f)", int(haveEye), double(eye.x), double(eye.y), double(eye.z));
        Str(out, "speed=%.0f onGround=%d scoped=%d", double(HorizontalSpeed(f, local)), int(OnGround(f, local)),
            int(Scoped(f, local)));

        const uintptr_t list = EntityList(*o);
        Str(out, "entity list=0x%llX", (unsigned long long)list);
        if (list) {
            Str(out, "stride 0x70 -> %d", ScoreStride(list, 0x70, f));
            Str(out, "stride 0x78 -> %d", ScoreStride(list, 0x78, f));
            Str(out, "stride 0x80 -> %d", ScoreStride(list, 0x80, f));
            const uintptr_t stride = ResolveStride(list, f);
            Str(out, "chosen stride=0x%llX", (unsigned long long)stride);
            if (stride) {
                for (int index = 1; index <= 40; ++index) {
                    const uintptr_t controller = PawnAt(list, index, stride);
                    std::uint32_t handle = 0;
                    if (controller && f.pawnHandle)
                        local_memory::Read(controller + f.pawnHandle, &handle, sizeof(handle));
                    const uintptr_t pawn = handle ? PawnAt(list, int(handle & 0x7FFF), stride) : 0;
                    int hp = 0;
                    std::uint8_t tm = 0;
                    if (pawn && f.health)
                        local_memory::Read(pawn + f.health, &hp, sizeof(hp));
                    if (pawn && f.team)
                        local_memory::Read(pawn + f.team, &tm, sizeof(tm));
                    uintptr_t bones = 0;
                    int count = 0;
                    const bool haveBones = pawn && ReadBones(*o, pawn, bones, count);
                    Vec3 head{};
                    const bool haveHead = haveBones && BonePos(bones, count, BoneHead, head);
                    Str(out,
                        "idx %2d ctl=0x%llX hndl=0x%08X pawn=0x%llX hp=%d team=%d bones=%d count=%d "
                        "head=%.1f,%.1f,%.1f",
                        index, (unsigned long long)controller, handle, (unsigned long long)pawn, hp, int(tm),
                        int(haveBones), count, double(head.x), double(head.y), double(head.z));
                }
            }
        }

        if (local && haveEye) {
            std::uint8_t localTeam = 0;
            if (f.team)
                local_memory::Read(local + f.team, &localTeam, sizeof(localTeam));
            const int targets = Collect(*o, f, local, int(localTeam), eye, settings.fov, settings.maxDistance);
            Str(out, "collected targets=%d", targets);

            const int weapon = WeaponIndex(*o, f, local);
            Str(out, "weapon def=%d damage=%.0f scopedWeapon=%d", weapon, double(WeaponDamage(weapon)),
                int(ScopedWeapon(weapon)));

            if (targets > 0) {
                const float hc = settings.minHitchance;
                const float dmg = settings.minDamage;
                const bool occ = g_occlusionReady.load();
                settings.minHitchance = 0.f;
                settings.minDamage = 0.f;
                g_occlusionReady.store(false);
                Solution best{};
                const bool ok = Solve(eye, WeaponDamage(weapon), best);
                settings.minHitchance = hc;
                settings.minDamage = dmg;
                g_occlusionReady.store(occ);
                Str(out, "solve relaxed ok=%d", int(ok));
                if (ok) {
                    Str(out, "  aim=%.1f,%.1f,%.1f dmg=%.0f hc=%.0f", double(best.point.x), double(best.point.y),
                        double(best.point.z), double(best.damage), double(best.hitchance));
                }
            }
        }
    }
    Str(out, "ticks=%u occl=%d", g_ticks.load(), int(g_occlusionReady.load()));

    try {
        std::error_code ec;
        std::filesystem::create_directories(kDiagPath.parent_path(), ec);
        std::ofstream file(kDiagPath, std::ios::trunc);
        if (file)
            file << out;
    } catch (...) {
    }
}

// ---------------------------------------------------------------------------
// public
// ---------------------------------------------------------------------------
inline void SetEnabled(bool enabled) {
    settings.enabled = enabled;
}
inline void SetHolding(bool holding) {
    g_holding.store(holding, std::memory_order_relaxed);
}
// The runtime calls this with false while the menu is open / game unfocused.
// Injected clicks were landing on menu widgets and toggling them at 50 Hz -
// that was the "menu glitching while rage is on".
inline void SetInputAllowed(bool allowed) {
    g_inputAllowed.store(allowed, std::memory_order_relaxed);
}
// No-recoil toggle, driven from the Aim tab.
inline void SetNoRecoil(bool enabled) {
    settings.noRecoil = enabled;
}
inline bool NoRecoilEnabled() {
    return settings.noRecoil;
}
inline const char* Status() {
    return g_status.load(std::memory_order_relaxed);
}
inline int TargetCount() {
    return g_targetCount.load(std::memory_order_relaxed);
}
inline float CurrentYaw() {
    return g_currentYaw.load(std::memory_order_relaxed);
}
inline bool OcclusionAvailable() {
    return g_occlusionReady.load(std::memory_order_relaxed);
}
inline unsigned Ticks() {
    return g_ticks.load(std::memory_order_relaxed);
}

inline void Tick() {
    g_ticks.fetch_add(1, std::memory_order_relaxed);

    // Heartbeat: if this file exists, Tick() is running.
    {
        static unsigned lastBeat = 0;
        const unsigned now = g_ticks.load(std::memory_order_relaxed);
        if (now - lastBeat >= 60 || lastBeat == 0) {
            lastBeat = now;
            try {
                std::ofstream beat(arctic::paths::DataFile(L"rage-heartbeat.txt"), std::ios::trunc);
                if (beat) {
                    beat << "ticks=" << now << "\nstatus=" << g_status.load(std::memory_order_relaxed)
                         << "\ntargets=" << g_targetCount.load(std::memory_order_relaxed) << "\nstride=0x" << std::hex
                         << g_stride.load(std::memory_order_relaxed) << std::dec
                         << "\nocclusion=" << (g_occlusionReady.load(std::memory_order_relaxed) ? 1 : 0)
                         << "\nantiAim=" << (settings.antiAim ? 1 : 0)
                         << "\naaValid=" << (g_fakeValid.load(std::memory_order_relaxed) ? 1 : 0)
                         << "\nnoRecoil=" << (settings.noRecoil ? 1 : 0)
                         << "\nrageEnabled=" << (settings.enabled ? 1 : 0) << "\nmode=" << settings.mode << "\n";
                }
            } catch (...) {
            }
        }
    }

    if (runtime_diagnostics::Bypassed()) {
        DropInputs();
        g_status = "Rage: bypass";
        return;
    }

    const auto o = runtime_offsets::Current();
    if (!o || !o->client || o->client != reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll"))) {
        g_status = "Rage: no schema";
        return;
    }

    const Fields f(*o);
    const uintptr_t local = LocalPawn(*o);
    if (!local) {
        g_status = "Rage: no local pawn";
        g_enemies.clear();
        g_targetCount.store(0);
        g_haveReal = false;
        DropInputs();
        return;
    }

    TrackShotResult(f);

    std::uint8_t localTeam = 0;
    if (f.team)
        local_memory::Read(local + f.team, &localTeam, sizeof(localTeam));

    Vec3 eye{};
    if (!EyeOf(f, local, eye)) {
        g_status = "Rage: eye unresolved";
        DropInputs();
        return;
    }

    g_occlusionReady.store(OcclusionReady(eye, local), std::memory_order_relaxed);

    const uintptr_t list = EntityList(*o);
    if (!list) {
        g_status = "Rage: entity list null";
        DropInputs();
        return;
    }
    if (!ResolveStride(list, f)) {
        g_status = "Rage: entity decode failed";
        g_targetCount.store(0);
        DropInputs();
        return;
    }

    const int targets = Collect(*o, f, local, int(localTeam), eye, settings.fov, settings.maxDistance);

    // Anti-aim fake angle: computed here every tick from the live camera and
    // applied by the frame hook at render start. Runs regardless of the
    // active/idle split - "anti aim on" means always faked.
    ComputeAntiAim(*o, eye);

    const bool held = g_holding.load(std::memory_order_relaxed) || KeyDownNow(settings.key);
    static bool toggleLatched = false;
    static bool keyWasDown = false;
    if (settings.mode == 1) {
        if (held && !keyWasDown)
            toggleLatched = !toggleLatched;
        keyWasDown = held;
    }
    // inputAllowed gates everything: menu open or game unfocused pauses rage
    // outright, so injected clicks never land on menu widgets and the camera
    // does not spin behind the menu.
    const bool inputAllowed = g_inputAllowed.load(std::memory_order_relaxed) && GameFocused();
    // mode 0 = hold, 1 = toggle, 2 = always on.
    const bool active = settings.enabled && inputAllowed &&
                        (settings.mode == 2 ? true : (settings.mode == 1 ? toggleLatched : held));
    g_aimActive.store(active, std::memory_order_relaxed);

    if (!active) {
        g_status = settings.enabled ? (inputAllowed ? "Rage: armed" : "Rage: paused") : "Rage: off";
        DropInputs();
        float vp = 0.f, vy = 0.f;
        if (ReadViewAngles(*o, vp, vy)) {
            g_realPitch = vp;
            g_realYaw = vy;
            g_haveReal = true;
        }
        return;
    }

    if (targets == 0) {
        g_status = "Rage: 0 targets";
        DropInputs();
        return;
    }

    const int weaponDef = WeaponIndex(*o, f, local);
    const float weaponDamage = WeaponDamage(weaponDef);

    // Autoscope: hold right-click until m_bIsScoped flips, then one release
    // edge. Scoped weapons only.

    Solution best{};
    if (!Solve(eye, weaponDamage, best)) {
        g_status = "Rage: no solution";
        DropAttack();
        StopKeys(false);
        return;
    }

    // The aim owns the camera while active; anti-aim only touches the pawn's
    // rendered angle from the frame hook.
    SetRealAngles(eye, best.point);
    WriteAngles(*o, g_realPitch, g_realYaw);

    g_status = best.wallbang ? "Rage: firing (wallbang)" : "Rage: firing";

    // Autostop: counter-strafe the movement the user is holding and hold fire
    // until horizontal speed is under the accuracy threshold.
    bool holdingForStop = false;
    if (settings.autostop && inputAllowed && OnGround(f, local) && HorizontalSpeed(f, local) > kStopSpeed) {
        StopKeys(true);
        holdingForStop = true;
        g_status = "Rage: stopping";
    } else {
        StopKeys(false);
    }

    if (settings.autofire && inputAllowed && !holdingForStop) {
        const unsigned long long now = GetTickCount64();
        if (g_pressTicks > 0) {
            --g_pressTicks; // still inside the press pulse
            if (!g_attackDown) {
                SendMouse(MOUSEEVENTF_LEFTDOWN);
                g_attackDown = true;
            }
        } else if (g_releaseTicks > 0) {
            --g_releaseTicks;
            if (g_attackDown) {
                SendMouse(MOUSEEVENTF_LEFTUP);
                g_attackDown = false;
            }
        } else {
            // Fresh shot: record once so TrackShotResult has a stable stamp.
            if (g_pendingShot.pawn != best.enemy->pawn || now - g_pendingShot.firedAt > 250)
                g_pendingShot = ShotRecord{best.enemy->pawn, best.enemy->index, best.enemy->health, now};
            SendMouse(MOUSEEVENTF_LEFTDOWN);
            g_attackDown = true;
            g_pressTicks = 2;
            g_releaseTicks = settings.shotDelayMs > 0.f ? std::max(1, int(settings.shotDelayMs / 15.f)) : 5;
        }
    } else {
        DropAttack();
    }
}

inline void Release() {
    DropInputs();
    g_pendingShot = {};
    g_haveReal = false;
    g_fakeValid.store(false, std::memory_order_relaxed);
}

} // namespace rage


