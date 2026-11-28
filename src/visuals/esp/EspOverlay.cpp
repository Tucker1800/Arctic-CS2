#include "src/runtime/ModuleNames.h"
#include "src/visuals/esp/SkeletonPose.hpp"
#include "src/visuals/esp/SoundEsp.hpp"
#include "src/menu/VisualEnhancements.hpp"
#include "src/menu/EspVisualStyle.hpp"
#include "src/visuals/esp/EspOverlay.hpp"
#include "src/visuals/esp/Glow.h"
#include "src/visuals/esp/PlayerListState.hpp"
#include "src/visuals/esp/PlayerStats.hpp"
#include "src/aim/AimCore.hpp"
#include "src/aim/TriggerCore.hpp"
#include "src/visuals/esp/NativeRadar.hpp"
#include "src/memory/LocalMemory.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "src/game-state/GsiServer.hpp"
#include "src/menu/Base_Menu.h"
#include "src/menu/HudPlacement.hpp"
#include "src/menu/Menu_State.hpp"
#include "imgui.h"
#include "src/resources/CsgoWeaponIcons.h"
#include "src/grenades/grenade_prediction.h"
#include "src/grenades/grenade_effects.h"
#include "src/grenades/grenade_trail.h"
#include "src/grenades/grenade_collision_mesh.h"
#include "src/grenades/grenade_imgui.h"
#include <tlhelp32.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <utility>
#include <unordered_map>
#include <chrono>
#include <cstdio>
#include <cfloat>
#include <array>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <filesystem>
#include <future>
#include <memory>
#include <map>
#include <optional>

namespace base_ui {
int GetWeaponLabelMode();
int GetWorldLabelMode(int kind); // weapons=0, bomb=3
bool GrenadePredictionEnabled();
ImU32 GrenadePredictionColour();
bool SpectatorListEnabled();
} // namespace base_ui

namespace {
// Compile-time defaults, so the binding table below can stay constexpr. The
// mutable copies are what the resolver overwrites and what the fallback
// restores.
constexpr uintptr_t kDefaultBuildNumber = build_compatibility::buildNumberOffset;
constexpr uintptr_t kDefaultEntityList = build_compatibility::fixedEntityListOffset;
constexpr uintptr_t kDefaultLocalPawn = build_compatibility::localPawnOffset;
constexpr uintptr_t kDefaultViewMatrix = 39252432;
constexpr uintptr_t kDefaultViewAngles = 39321608;

constexpr uintptr_t kDefaultHealth = 844, kDefaultTeam = 999, kDefaultScene = 816;
constexpr uintptr_t kDefaultOrigin = 200, kDefaultDormant = 259;
constexpr uintptr_t kDefaultPawnHandle = 2348, kDefaultPlayerName = 1788;
constexpr uintptr_t kEntityStride = 112;
constexpr uintptr_t kDefaultHighestEntityIndex = 8480, kDefaultIdentity = 16;
constexpr uintptr_t kDefaultDesignerName = 32, kDefaultOwner = 1312;

constexpr uintptr_t kDefaultRenderColour = 3232;
// Optional collision data from the bundled schema; failed reads use type bounds.
constexpr uintptr_t kDefaultCollision = 832, kDefaultBoundsMin = 64;
constexpr uintptr_t kDefaultBoundsMax = 76, kDefaultRotation = 212;

constexpr uintptr_t kDefaultWeaponServices = 4848, kDefaultActiveWeapon = 96;
constexpr uintptr_t kDefaultItemServices = 4856, kDefaultHasDefuser = 72;

uintptr_t kBuildNumber = kDefaultBuildNumber;
uintptr_t kEntityList = kDefaultEntityList;
uintptr_t kLocalPawn = kDefaultLocalPawn;
uintptr_t kViewMatrix = kDefaultViewMatrix;
uintptr_t kViewAngles = kDefaultViewAngles;

uintptr_t kHealth = kDefaultHealth, kTeam = kDefaultTeam, kScene = kDefaultScene;
uintptr_t kOrigin = kDefaultOrigin, kDormant = kDefaultDormant;
uintptr_t kPawnHandle = kDefaultPawnHandle, kPlayerName = kDefaultPlayerName;
uintptr_t kSteamId = 0, kConnected = 0;
uintptr_t kHighestEntityIndex = kDefaultHighestEntityIndex, kIdentity = kDefaultIdentity;
uintptr_t kDesignerName = kDefaultDesignerName, kOwner = kDefaultOwner;

uintptr_t kRenderColour = kDefaultRenderColour;
uintptr_t kCollision = kDefaultCollision, kBoundsMin = kDefaultBoundsMin;
uintptr_t kBoundsMax = kDefaultBoundsMax, kRotation = kDefaultRotation;

uintptr_t kWeaponServices = kDefaultWeaponServices, kActiveWeapon = kDefaultActiveWeapon;
uintptr_t kItemServices = kDefaultItemServices, kHasDefuser = kDefaultHasDefuser;

std::shared_ptr<const runtime_offsets::Snapshot> attachedOffsets;
struct Binding {
    uintptr_t* target;
    uintptr_t fallback;
    const char* name;
    bool global;
};
// Namespace scope and constexpr on purpose: a function-local static with a
// runtime initialiser lives in .data and depends on the CRT guard machinery,
// which leaves it zeroed in this image. Constant data is emitted pre-filled.
constexpr Binding kBindings[]{
    {&kBuildNumber, kDefaultBuildNumber, "dwBuildNumber", true},
    {&kEntityList, kDefaultEntityList, "dwEntityList", true},
    {&kLocalPawn, kDefaultLocalPawn, "dwLocalPlayerPawn", true},
    {&kViewMatrix, kDefaultViewMatrix, "dwViewMatrix", true},
    {&kViewAngles, kDefaultViewAngles, "dwViewAngles", true},
    {&kHighestEntityIndex, kDefaultHighestEntityIndex, "dwGameEntitySystem_highestEntityIndex", true},
    {&kHealth, kDefaultHealth, "C_BaseEntity::m_iHealth", false},
    {&kTeam, kDefaultTeam, "C_BaseEntity::m_iTeamNum", false},
    {&kScene, kDefaultScene, "C_BaseEntity::m_pGameSceneNode", false},
    {&kOrigin, kDefaultOrigin, "CGameSceneNode::m_vecAbsOrigin", false},
    {&kDormant, kDefaultDormant, "CGameSceneNode::m_bDormant", false},
    {&kPawnHandle, kDefaultPawnHandle, "CCSPlayerController::m_hPlayerPawn", false},
    {&kPlayerName, kDefaultPlayerName, "CBasePlayerController::m_iszPlayerName", false},
    {&kIdentity, kDefaultIdentity, "CEntityInstance::m_pEntity", false},
    {&kDesignerName, kDefaultDesignerName, "CEntityIdentity::m_designerName", false},
    {&kOwner, kDefaultOwner, "C_BaseEntity::m_hOwnerEntity", false},
    {&kRenderColour, kDefaultRenderColour, "C_BaseModelEntity::m_clrRender", false},
    {&kCollision, kDefaultCollision, "C_BaseEntity::m_pCollision", false},
    {&kBoundsMin, kDefaultBoundsMin, "CCollisionProperty::m_vecMins", false},
    {&kBoundsMax, kDefaultBoundsMax, "CCollisionProperty::m_vecMaxs", false},
    {&kRotation, kDefaultRotation, "CGameSceneNode::m_angAbsRotation", false},
    {&kWeaponServices, kDefaultWeaponServices, "C_BasePlayerPawn::m_pWeaponServices", false},
    {&kActiveWeapon, kDefaultActiveWeapon, "CPlayer_WeaponServices::m_hActiveWeapon", false},
    {&kItemServices, kDefaultItemServices, "C_BasePlayerPawn::m_pItemServices", false},
    {&kHasDefuser, kDefaultHasDefuser, "CCSPlayer_ItemServices::m_bHasDefuser", false},
};
void SelectOffsets(const std::shared_ptr<const runtime_offsets::Snapshot>& snapshot) {
    for (const auto& binding : kBindings) {
        // Canary: a zeroed row degrades to its fallback instead of faulting.
        if (!binding.target || !binding.name)
            continue;
        *binding.target = snapshot ? (binding.global ? snapshot->Global(binding.name) : snapshot->Field(binding.name))
                                   : binding.fallback;
    }
    // Optional identity field: no raw offset fallback on unknown builds.
    kSteamId = snapshot ? snapshot->OptionalField("CBasePlayerController::m_steamID") : 0;
    kConnected = snapshot ? snapshot->OptionalField("CBasePlayerController::m_iConnected") : 0;
}

// In-process reads go straight to the address; the guard page fault path is
// handled by __try. Leaf function with no C++ objects, so it is safe to use
// from any caller. Removes the process handle and the per-read syscall.
bool readRaw(uintptr_t address, void* out, size_t bytes) {
    if (!address)
        return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int NamedBone(uintptr_t pawn, uintptr_t lookupAddress, const char* name) {
#ifdef ARCTIC_MOCK_MEMORY
#ifdef ARCTIC_MOCK_BONE_LOOKUP
    return ARCTIC_MOCK_BONE_LOOKUP(pawn, lookupAddress, name);
#else
    return -1;
#endif
#else
    constexpr unsigned char expected[] = {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0x89, 0x30, 0x03, 0x00,
                                          0x00, 0x48, 0x8b, 0xda, 0x48, 0x8b, 0x01, 0xff, 0x50, 0x68, 0x48, 0x8b};
    unsigned char actual[sizeof(expected)]{};
    if (!readRaw(lookupAddress, actual, sizeof(actual)) || std::memcmp(actual, expected, sizeof(actual)))
        return -1;
    using Lookup = int(__fastcall*)(void*, const char*);
    __try {
        const int index = reinterpret_cast<Lookup>(lookupAddress)(reinterpret_cast<void*>(pawn), name);
        return index >= 0 && index < 256 ? index : -1;
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        return -1;
    }
#endif
}

aim_core::Gate aimGate;
uintptr_t aimLocalPawn = 0;
std::string aimStatus = "Aimbot: disabled";
bool aimPaused = false;
aim_core::Gate triggerGate;
std::string triggerStatus = "Triggerbot: disabled";
bool triggerPaused = false;
uintptr_t triggerLocalPawn = 0;
ULONGLONG triggerReleaseAt = 0;
#ifdef _WIN32
bool SendTriggerInput(DWORD flags) {
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = flags;
    return SendInput(1, &input, sizeof(input)) == 1;
}
bool ReleaseTriggerInput() {
    if (!triggerReleaseAt)
        return true;
    if (!SendTriggerInput(MOUSEEVENTF_LEFTUP))
        return false;
    triggerReleaseAt = 0;
    return true;
}
#endif
struct Vec3 {
    float x, y, z;
};

struct Player {
    Vec3 pos;
    uintptr_t node, pawn, controller;
    std::uint32_t pawnHandle;
    std::uint64_t steamId = 0;
    int health;
    int team;
    char name[128];
};

int worldHighest = 0, worldNamedWeapons = 0;
struct WorldWeapon {
    uintptr_t entity, node;
    std::string name;
    int kind = 0;
    unsigned slot = 0;
};

// Pseudo-handle to ourselves: no OpenProcess, no handle-table entry. It is
// only used as an attached flag now that reads and writes are direct.
HANDLE process = nullptr;
HANDLE tintProcess = nullptr;

DWORD attachedPid = 0;

uintptr_t client = 0, engine = 0;

uintptr_t localNode = 0;

uintptr_t entityList = 0;

// Independent deadlines: aim, trigger and the render refresh used to share
// one timer, so whichever ran first starved the others.
ULONGLONG retryAt = 0, aimPollAt = 0, triggerPollAt = 0, renderPollAt = 0;

ULONGLONG worldPollAt = 0;

int localTeam = 0;

float matrix[16]{};

std::vector<Player> players;

std::vector<WorldWeapon> weapons, pendingWeapons;
uintptr_t weaponList = 0;
int weaponCursor = 1, pendingNamedWeapons = 0;

void ClearWeapons() {
    weapons.clear();
    pendingWeapons.clear();
    weaponList = 0;
    weaponCursor = 1;
    worldHighest = worldNamedWeapons = pendingNamedWeapons = 0;
}
struct AreaVisual {
    arctic::grenades::LiveEffect effect;
    std::array<arctic::grenades::Vec3, 48> perimeter{};
    ULONGLONG firstSeen = 0;
    bool useGameClock = false;
    // True once the index holds a landed inferno rather than a projectile,
    // so the countdown can restart at detonation.
    bool landed = false;
};
// Trail state is keyed by entity index, not pointer, so a projectile that is
// gone can still be recognised as gone and converted into a landing.
struct TrailState {
    uintptr_t entity = 0;
    std::string name;
    arctic::grenades::GrenadeTrail trail;
    ULONGLONG seen = 0;
};
// A molotov that stopped being visible: the last trail point is where it
// detonated. The ring is anchored to this instead of to an entity, because
// the inferno that appears on landing sits at an unrelated index that the
// rolling scan may never reach before the fire burns out.
struct Landing {
    arctic::grenades::Vec3 position{};
    ULONGLONG at = 0;
    ULONGLONG expire = 0;
};
std::map<int, uintptr_t> areaCandidates;
std::map<uintptr_t, AreaVisual> liveAreas;
std::map<int, TrailState> grenadeTrails;
std::vector<Landing> molotovLandings;
std::string areaStatus = "Live areas: disabled";
int areaCursor = 1, areaTick = -1;
uintptr_t areaList = 0;
ULONGLONG areaPoll = 0;
void ClearAreas() {
    areaCandidates.clear();
    liveAreas.clear();
    grenadeTrails.clear();
    molotovLandings.clear();
    areaCursor = 1;
    areaTick = -1;
    areaList = 0;
    areaPoll = 0;
}

std::string status = "Waiting for CS2";

std::string diagnostics = "No game data yet";

// Physics geometry is hash-bound to the installed map. Throw parameters,
// spherical hull and effect footprints remain explicitly estimated.
std::string trajectoryStatus = "Trajectory: disabled";
Vec3 lastLocalSample{};
Vec3 localThrowVelocity{};
ULONGLONG lastLocalSampleAt = 0;
using CollisionMeshPtr = std::shared_ptr<const arctic::grenades::CollisionMesh>;
struct MeshLoadResult {
    CollisionMeshPtr mesh;
    std::string error, map, stamp;
    unsigned generation = 0;
};
CollisionMeshPtr collisionMesh;
std::future<MeshLoadResult> collisionLoading;
ULONGLONG collisionCheckAt = 0;
std::string collisionError = "no map mesh", collisionMap, collisionStamp, collisionAttempt;
unsigned collisionGeneration = 0;

std::filesystem::path GetCollisionObjPath(const std::string& map) {
    wchar_t overridePath[32768]{};
    DWORD length = GetEnvironmentVariableW(L"ARCTIC_COLLISION_OBJ", overridePath, 32768);
    if (length)
        return length < 32768 ? std::filesystem::path(overridePath) : std::filesystem::path{};
    MEMORY_BASIC_INFORMATION mem{};
    if (!VirtualQuery(reinterpret_cast<const void*>(&GetCollisionObjPath), &mem, sizeof(mem)))
        return {};
    wchar_t modulePath[32768]{};
    length = GetModuleFileNameW(reinterpret_cast<HMODULE>(mem.AllocationBase), modulePath, 32768);
    if (!length || length >= 32768)
        return {};
    return std::filesystem::path(modulePath).parent_path() / L"collision" / (map + ".obj");
}
std::filesystem::path InstalledMapPath(const std::string& map) {
    // GetModuleFileNameW on our own image: no handle required.
    wchar_t exe[32768]{};
    DWORD length = GetModuleFileNameW(nullptr, exe, 32768);
    if (!length || length >= 32768)
        return {};
    return std::filesystem::path(exe).parent_path().parent_path().parent_path() / L"csgo" / L"maps" / (map + ".vpk");
}
void ResetCollision() {
    ++collisionGeneration;
    collisionMesh.reset();
    collisionStamp.clear();
    collisionAttempt.clear();
    collisionCheckAt = 0;
}
void CheckCollisionMesh(ULONGLONG now) {
    try {
        namespace gr = arctic::grenades;
        const auto state = Gsi().Snapshot();
        const bool fresh = state.received != std::chrono::steady_clock::time_point{} &&
                           std::chrono::steady_clock::now() - state.received < std::chrono::seconds(3);
        const std::string map = fresh && gr::SafeMapName(state.map) ? state.map : "";
        if (map != collisionMap) {
            ResetCollision();
            ClearAreas();
            collisionMap = map;
        }
        // Consume old jobs, but never install geometry from a previous map/session.
        if (collisionLoading.valid() &&
            collisionLoading.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready) {
            try {
                const auto result = collisionLoading.get();
                if (result.generation == collisionGeneration && result.map == collisionMap &&
                    result.stamp == collisionStamp) {
                    collisionMesh = result.mesh;
                    collisionError = result.error;
                }
            } catch (...) {
                collisionMesh.reset();
                collisionError = "geometry load failed";
            }
        }
        if (map.empty()) {
            collisionError = "fresh GSI map required (" + state.status + ")";
            return;
        }
        if (now < collisionCheckAt)
            return;
        collisionCheckAt = now + 1000;
        const auto path = GetCollisionObjPath(map), source = InstalledMapPath(map);
        if (!gr::LocalGeometryPath(path) || !gr::LocalGeometryPath(source)) {
            collisionMesh.reset();
            collisionError = "geometry requires absolute local paths / a registered module";
            return;
        }
        const auto stamp = path.string() + "|" + gr::CollisionFileStamp(path) + "|" +
                           gr::CollisionFileStamp(std::filesystem::path(path.wstring() + L".json")) + "|" +
                           gr::CollisionFileStamp(std::filesystem::path(path.wstring() + L".bvh")) + "|" +
                           source.string() + "|" + gr::CollisionFileStamp(source);
        if (stamp != collisionStamp) {
            collisionMesh.reset();
            collisionStamp = stamp;
            ++collisionGeneration;
        } else if (collisionMesh)
            return;
        if (collisionLoading.valid() || collisionAttempt == stamp)
            return;
        collisionAttempt = stamp;
        collisionError = "loading/checking map physics ...";
        const unsigned generation = collisionGeneration;
        collisionLoading = std::async(std::launch::async, [path, source, map, stamp, generation]() -> MeshLoadResult {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            MeshLoadResult result;
            result.map = map;
            result.stamp = stamp;
            result.generation = generation;
            result.mesh = gr::LoadVerifiedMapObj(path, source, map, result.error);
            return result;
        });
    } catch (...) {
        ResetCollision();
        collisionCheckAt = now + 5000;
        collisionError = "geometry path/load request failed";
    }
}

int controllersFound = 0, pawnsFound = 0;

struct Motion {
    Vec3 pos{}, velocity{};
    ULONGLONG changed = 0, seen = 0;
    bool initialized = false;
    // ESP bar animation stays with the pawn's existing per-entity motion state.
    // No extra game reads, timers, or allocations on the render path.
    float shownHealth = 100.f, shownArmor = 0.f;
    ULONGLONG barsUpdated = 0;
    bool barsInitialized = false;
};

std::unordered_map<uintptr_t, Motion> motion;

struct PawnIdentity {
    uintptr_t controller;
    std::uint32_t handle;
};

struct TintBackup {
    PawnIdentity identity{};
    std::uint32_t original = 0, applied = 0;
    bool written = false;
};

std::unordered_map<uintptr_t, TintBackup> tintBackups;

std::string tintStatus = "Model tint: off";

std::recursive_mutex stateMutex;
// Guards tintBackups/tintProcess/tintStatus only. Held by the tint worker
// for the duration of a write pass, never by the render thread except in
// clearTint, so the render loop is not stalled behind tint writes.
std::recursive_mutex tintMutex;

std::condition_variable_any tintWake;

std::thread tintWorker;

bool tintWorkerStop = false;

base_ui::LiveEspSettings tintSettings{};

float predictionMs = 0.f, frameMs = 0.f, sampleMs = 0.f;

ULONGLONG previousFrame = 0;

void clearTint();

void disconnect() {
    ClearAreas();
    {
        std::lock_guard<std::recursive_mutex> tint(tintMutex);
        clearTint();
    }
    if (process)
        CloseHandle(process);
    process = nullptr;
    attachedPid = 0;
    client = engine = localNode = entityList = 0;
    players.clear();
    player_list::ClearPlayers();
    ClearWeapons();
    worldPollAt = 0;
    localTeam = 0;
    controllersFound = pawnsFound = 0;
    diagnostics = "No game data yet";
    motion.clear();
    previousFrame = 0;
    sampleMs = 0.f;
    aimPollAt = triggerPollAt = renderPollAt = 0;
    trajectoryStatus = "Trajectory: disconnected";
    lastLocalSampleAt = 0;
    localThrowVelocity = {};
}

template <class T> bool read(uintptr_t address, T& result) {
    return address && process && readRaw(address, &result, sizeof(T));
}

uintptr_t module(DWORD pid, const wchar_t* name) {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    if (snapshot == INVALID_HANDLE_VALUE)
        return 0;
    MODULEENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    uintptr_t result = 0;
    if (Module32FirstW(snapshot, &entry))
        do {
            if (_wcsicmp(entry.szModule, name) == 0) {
                result = reinterpret_cast<uintptr_t>(entry.modBaseAddr);
                break;
            }
        } while (Module32NextW(snapshot, &entry));
    CloseHandle(snapshot);
    return result;
}

bool attach(HWND game, ULONGLONG now) {
    DWORD pid = 0;
    if (!game || !IsWindow(game) || !GetWindowThreadProcessId(game, &pid)) {
        disconnect();
        status = "Waiting for CS2";
        return false;
    }
    if (attachedPid && (pid != attachedPid || (process && WaitForSingleObject(process, 0) != WAIT_TIMEOUT))) {
        disconnect();
        retryAt = 0;
    }
    auto snapshot = runtime_offsets::Current();
    if (snapshot && (!snapshot->espReady || pid != GetCurrentProcessId() ||
                     snapshot->client != reinterpret_cast<uintptr_t>(GetModuleHandleW(arctic::names::ClientDll())) ||
                     snapshot->engine != reinterpret_cast<uintptr_t>(GetModuleHandleW(L"engine2.dll")) ||
                     snapshot->schema != reinterpret_cast<uintptr_t>(GetModuleHandleW(L"schemasystem.dll"))))
        snapshot.reset();
    if (process && snapshot != attachedOffsets) {
        disconnect();
        retryAt = 0;
    }
    if (process)
        return true;
    if (now < retryAt)
        return false;
    retryAt = now + 3000;

    // Pseudo-handle: no OpenProcess, nothing in the handle table.
    process = GetCurrentProcess();
    attachedPid = pid;
    SelectOffsets(snapshot);
    attachedOffsets = snapshot;
    client = module(pid, arctic::names::ClientDll());
    engine = module(pid, L"engine2.dll");
    int build = 0;
    if (!client || !engine || !read(engine + kBuildNumber, build)) {
        disconnect();
        status = "ESP: game modules unavailable";
        return false;
    }
    if (snapshot ? snapshot->build != build : build != build_compatibility::fixedLayoutBuild) {
        disconnect();
        status = "ESP: detected build " + std::to_string(build) + " is unsupported";
        return false;
    }
    status = "ESP: connected";
    aimPollAt = triggerPollAt = renderPollAt = 0;
    return true;
}

uintptr_t resolve(uintptr_t list, unsigned index) {
    index &= 0x7fff;
    uintptr_t chunk = 0, entity = 0;
    if (!index || !read(list + 16 + 8 * (index >> 9), chunk) || !chunk)
        return 0;
    if (!read(chunk + kEntityStride * (index & 511), entity))
        return 0;
    return entity;
}

bool designerName(uintptr_t entity, char (&name)[64]) {
    uintptr_t identity = 0, address = 0;
    if (!read(entity + kIdentity, identity) || !identity || !read(identity + kDesignerName, address) || !address ||
        !readRaw(address, name, sizeof(name) - 1) || !name[0])
        return false;
    name[sizeof(name) - 1] = 0;
    return true;
}

// Uses the same validated active-weapon handle / designer-name access that
// the existing player-weapon ESP uses. Unknown weapons never draw an arc.
std::optional<arctic::grenades::GrenadeKind> equippedGrenade(uintptr_t* activeWeapon = nullptr) {
    using namespace arctic::grenades;
    if (!entityList)
        return std::nullopt;
    uintptr_t pawn = 0, services = 0;
    std::uint32_t handle = 0;
    if (!read(client + kLocalPawn, pawn) || !pawn || !read(pawn + kWeaponServices, services) || !services ||
        !read(services + kActiveWeapon, handle) || !handle || handle == 0xffffffffu)
        return std::nullopt;
    const uintptr_t weapon = resolve(entityList, handle);
    char name[64]{};
    if (!weapon || !designerName(weapon, name))
        return std::nullopt;
    if (activeWeapon)
        *activeWeapon = weapon;
    if (std::strcmp(name, "weapon_hegrenade") == 0)
        return GrenadeKind::HE;
    if (std::strcmp(name, "weapon_flashbang") == 0)
        return GrenadeKind::Flashbang;
    if (std::strcmp(name, "weapon_smokegrenade") == 0)
        return GrenadeKind::Smoke;
    if (std::strcmp(name, "weapon_molotov") == 0)
        return GrenadeKind::Molotov;
    if (std::strcmp(name, "weapon_decoy") == 0)
        return GrenadeKind::Decoy;
    if (std::strcmp(name, "weapon_incgrenade") == 0)
        return GrenadeKind::Incendiary;
    return std::nullopt;
}

const char* grenadeLabel(arctic::grenades::GrenadeKind kind) {
    using G = arctic::grenades::GrenadeKind;
    switch (kind) {
    case G::HE:
        return "HE";
    case G::Flashbang:
        return "Flash";
    case G::Smoke:
        return "Smoke";
    case G::Molotov:
        return "Molotov";
    case G::Decoy:
        return "Decoy";
    case G::Incendiary:
        return "Incendiary";
    }
    return "Unknown";
}

std::string UppercaseLabel(std::string label) {
    for (char& c : label) {
        if (c >= 'a' && c <= 'z')
            c = static_cast<char>(c - 'a' + 'A');
    }
    return label;
}

bool IsUnownedWeapon(uintptr_t entity, uintptr_t list) {
    std::uint32_t owner = 0;
    if (!read(entity + kOwner, owner))
        return false;
    if (!owner || owner == 0xffffffffu)
        return true;
    if (!attachedOffsets || !attachedOffsets->schemaLayout)
        return false;
    const auto offset = attachedOffsets->OptionalField("CPlayer_WeaponServices::m_hMyWeapons");
    const auto pawn = resolve(list, owner);
    uintptr_t services = 0, memory = 0;
    int count = 0, capacity = 0;
    if (!offset || !pawn || !read(pawn + kWeaponServices, services) || !services)
        return false;
    const auto inventory = services + offset;
    if (!read(inventory, count) || !read(inventory + 8, memory) || !read(inventory + 16, capacity) || count < 0 ||
        count > 64 || capacity < count || capacity > 1024 || (count && !memory))
        return false;
    for (int i = 0; i < count; ++i) {
        std::uint32_t handle = 0;
        if (!read(memory + sizeof(handle) * i, handle))
            return false;
        if (handle && handle != 0xffffffffu) {
            const auto carried = resolve(list, handle);
            if (carried == entity)
                return false;
        }
    }
    return true;
}

// Sweeps are budgeted like DrawLiveAreas: the highest entity index can reach
// 32767, and resolving all of it in one pass is ~160k reads.
void updateWeapons() {
    uintptr_t list = 0;
    int highest = 0;
    if (!read(client + kEntityList, list) || !list) {
        ClearWeapons();
        return;
    }
    if (!read(list + kHighestEntityIndex, highest) || highest < 1 || highest > 32767)
        highest = 0;
    if (weaponList != list) {
        ClearWeapons();
        weaponList = list;
    }
    worldHighest = highest;
    const int lastSlot = std::max(highest, 1024);

    const auto started = std::chrono::steady_clock::now();
    for (int scanned = 0; scanned < 512; ++scanned) {
        const int i = weaponCursor;
        if (i > lastSlot || (scanned && std::chrono::steady_clock::now() - started > std::chrono::microseconds(400)))
            break;
        ++weaponCursor;
        const uintptr_t entity = resolve(list, static_cast<unsigned>(i));
        uintptr_t node = 0;
        char name[64]{};
        if (!entity || !designerName(entity, name))
            continue;
        const bool isWeapon = std::strncmp(name, "weapon_", 7) == 0 && name[7];
        const bool hostage = std::strcmp(name, "hostage_entity") == 0 || std::strcmp(name, "hostage") == 0;
        if (!isWeapon && !hostage)
            continue;
        if (isWeapon)
            ++pendingNamedWeapons;
        if (!read(entity + kScene, node) || !node)
            continue;
        if (isWeapon && !IsUnownedWeapon(entity, list))
            continue;
        const int kind = hostage ? 2 : std::strcmp(name, "weapon_c4") == 0 ? 3 : 0;
        pendingWeapons.push_back({entity, node,
                                  hostage     ? "Hostage"
                                  : kind == 3 ? "Bomb"
                                              : name + 7,
                                  kind, static_cast<unsigned>(i)});
    }
    if (weaponCursor > lastSlot) {
        weapons.swap(pendingWeapons);
        pendingWeapons.clear();
        weaponCursor = 1;
        worldNamedWeapons = pendingNamedWeapons;
        pendingNamedWeapons = 0;
    }
}

// Collect connected controllers independently of ESP visibility and alive
// pawns. Preferences only apply to verified SteamID64s, not reused slots.
void RefreshPlayerRoster(uintptr_t list) {
    std::vector<player_list::PlayerInfo> roster;
    for (unsigned i = 1; i <= 64; ++i) {
        const uintptr_t controller = resolve(list, i);
        if (!controller)
            continue;
        std::uint32_t handle = 0;
        const bool hasHandle = read(controller + kPawnHandle, handle) && handle != 0xffffffffu;
        if (kConnected) {
            int connected = 0;
            // Only an empty slot is rejected: None with no pawn handle. Any
            // other value is accepted so one odd read cannot hide the roster.
            if (read(controller + kConnected, connected) && connected == 0 && !hasHandle)
                continue;
        }
        player_list::PlayerInfo row{};
        char name[128]{};
        if (!readRaw(controller + kPlayerName, name, sizeof(name) - 1) || !name[0])
            continue;
        name[sizeof(name) - 1] = 0;
        row.name = name;
        if (kSteamId) {
            std::uint64_t id = 0;
            if (read(controller + kSteamId, id) && id >= 76561197960265728ull && id < 76561250000000000ull)
                row.steamId = id;
        }
        if (hasHandle) {
            const auto pawn = resolve(list, handle);
            std::uint8_t team = 0;
            if (pawn && read(pawn + kTeam, team))
                row.team = team;
            if (pawn)
                read(pawn + kHealth, row.health);
            row.pawnHandle = handle;
        }
        roster.push_back(std::move(row));
    }
    player_list::Publish(std::move(roster));
}

void update() {
    // The previous roster stays until RefreshPlayerRoster publishes, so an
    // early return during a round transition does not blank the list mid-frame.
    uintptr_t list = 0, local = 0;
    float view[16]{};
    std::vector<Player> next;
    controllersFound = pawnsFound = 0;
    int localHealth = 0;
    std::uint8_t team = 0;
    if (!read(client + kEntityList, list) || !list) {
        {
            std::lock_guard<std::recursive_mutex> tint(tintMutex);
            clearTint();
        }
        players.clear();
        localNode = entityList = 0;
        status = "ESP: waiting for game state";
        diagnostics = "No valid game data";
        return;
    }
    // The roster does not depend on a live local pawn, so it is published
    // before the health and view gates: the list stays usable while dead,
    // spectating or between rounds.
    if (!read(client + kLocalPawn, local) || !local || !read(client + kViewMatrix, view) ||
        !read(local + kTeam, team) || !read(local + kHealth, localHealth) || (team != 2 && team != 3) ||
        localHealth < 0 || localHealth > 100) {
        {
            std::lock_guard<std::recursive_mutex> tint(tintMutex);
            clearTint();
        }
        players.clear();
        localNode = entityList = 0;
        status = "ESP: waiting for game state";
        diagnostics = "No valid game data";
        return;
    }
    for (float v : view)
        if (!std::isfinite(v)) {
            {
                std::lock_guard<std::recursive_mutex> tint(tintMutex);
                clearTint();
            }
            players.clear();
            status = "ESP: invalid view matrix";
            diagnostics = "No valid game data";
            return;
        }

    if (attachedOffsets && attachedOffsets->schemaLayout) {
        bool localPawnResolved = false;
        for (unsigned i = 1; i <= 64; ++i) {
            const uintptr_t controller = resolve(list, i);
            std::uint32_t handle = 0;
            if (controller && read(controller + kPawnHandle, handle) && handle != 0xffffffffu &&
                resolve(list, handle) == local) {
                localPawnResolved = true;
                break;
            }
        }
        if (!localPawnResolved) {
            {
                std::lock_guard<std::recursive_mutex> tint(tintMutex);
                clearTint();
            }
            players.clear();
            localNode = entityList = 0;
            status = "ESP: schema entity layout check pending";
            diagnostics = "No controller handle resolved to the local pawn";
            return;
        }
    }

    RefreshPlayerRoster(list);
    for (unsigned i = 1; i <= 64; ++i) {
        uintptr_t controller = resolve(list, i), pawn = 0, node = 0;
        std::uint32_t handle = 0;
        if (!controller)
            continue;
        ++controllersFound;
        if (!read(controller + kPawnHandle, handle) || handle == 0xffffffffu)
            continue;
        pawn = resolve(list, handle);
        if (!pawn || pawn == local)
            continue;
        ++pawnsFound;
        if (!read(pawn + kScene, node) || !node)
            continue;
        std::uint8_t dormant = 0, playerTeam = 0;
        Player p{};
        if (!read(node + kDormant, dormant) || dormant || !read(node + kOrigin, p.pos) ||
            !read(pawn + kHealth, p.health) || !read(pawn + kTeam, playerTeam))
            continue;
        if (p.health <= 0 || p.health > 100 || (playerTeam != 2 && playerTeam != 3) || !std::isfinite(p.pos.x) ||
            !std::isfinite(p.pos.y) || !std::isfinite(p.pos.z))
            continue;
        p.team = playerTeam;
        p.node = node;
        p.pawn = pawn;
        p.controller = controller;
        p.pawnHandle = handle;
        if (kSteamId)
            read(controller + kSteamId, p.steamId);
        if (!readRaw(controller + kPlayerName, p.name, sizeof(p.name) - 1) || !p.name[0]) {
            strncpy_s(p.name, sizeof(p.name), "Player", _TRUNCATE);
        }
        p.name[sizeof(p.name) - 1] = 0;
        next.push_back(p);
    }
    uintptr_t node = 0;
    localNode = read(local + kScene, node) ? node : 0;
    entityList = list;
    std::copy(view, view + 16, matrix);
    localTeam = team;
    players = std::move(next);
    status = "ESP: connected";
}

bool ReadAimPunch(const runtime_offsets::Snapshot& offsets, uintptr_t pawn, aim_core::Angles& punch) {
    const auto field = [&](const char* name) {
        const auto it = offsets.fields.find(name);
        return it == offsets.fields.end() ? uintptr_t(0) : it->second;
    };
    const auto shotsOffset = field("C_CSPlayerPawn::m_iShotsFired");
    const auto servicesOffset = field("C_CSPlayerPawn::m_pAimPunchServices");
    const auto punchOffset = field("CCSPlayer_AimPunchServices::m_predictableBaseAngle");
    int shots = 0;
    if (!shotsOffset || !servicesOffset || !punchOffset || !read(pawn + shotsOffset, shots))
        return false;
    if (shots <= 0) {
        punch = {};
        return true;
    }
    uintptr_t services = 0;
    return read(pawn + servicesOffset, services) && services && read(services + punchOffset, punch) &&
           std::abs(punch.pitch) <= 45.f && std::abs(punch.yaw) <= 45.f;
}

bool project(const Vec3& v, const ImVec2& size, ImVec2& out, float* depth = nullptr) {
    float w = matrix[12] * v.x + matrix[13] * v.y + matrix[14] * v.z + matrix[15];
    if (w < 0.01f || !std::isfinite(w))
        return false;
    float x = (matrix[0] * v.x + matrix[1] * v.y + matrix[2] * v.z + matrix[3]) / w;
    float y = (matrix[4] * v.x + matrix[5] * v.y + matrix[6] * v.z + matrix[7]) / w;
    if (!std::isfinite(x) || !std::isfinite(y) || std::abs(x) > 4 || std::abs(y) > 4)
        return false;
    if (depth) *depth = std::clamp((matrix[8] * v.x + matrix[9] * v.y + matrix[10] * v.z + matrix[11]) / w, 0.f, 1.f);
    out = ImVec2((x + 1) * size.x * .5f, (1 - y) * size.y * .5f);
    return true;
}
void OutlinedGrenadeLine(ImDrawList* draw, ImVec2 a, ImVec2 b, ImU32 colour, float thickness = 1.5f) {
    const ImU32 outline = colour & IM_COL32_A_MASK;
    draw->AddLine(a, b, outline, thickness + 2.f);
    draw->AddLine(a, b, colour, thickness);
}
bool TrailProjectile(const char* name) {
    return !strcmp(name, "smokegrenade_projectile") || !strcmp(name, "flashbang_projectile") ||
           !strcmp(name, "molotov_projectile");
}
bool FireProjectile(const char* name) {
    return !strcmp(name, "molotov_projectile") || !strcmp(name, "incgrenade_projectile");
}

void DrawSmokeEventTimers(ImDrawList* draw, ImVec2 size, ULONGLONG now) {
    if (!base_ui::GrenadePredictionEnabled())
        return;
    draw->PushClipRect(ImVec2(0, 0), size, true);
    for (const auto& smoke : sound_esp::ActiveSmokeDetonations(now)) {
        const auto& center = smoke.position;
        const bool entityAlreadyDrawn = std::any_of(liveAreas.begin(), liveAreas.end(), [&](const auto& item) {
            const auto& area = item.second;
            if (area.effect.kind != arctic::grenades::EffectKind::Smoke)
                return false;
            const auto diff = area.effect.center - arctic::grenades::Vec3{center.x, center.y, center.z};
            const auto timer = area.useGameClock ? arctic::grenades::RemainingEffect(area.effect, areaTick)
                                                 : arctic::grenades::EffectTimer{};
            return diff.length_sq() < 64.f * 64.f &&
                   (timer.known ? timer.remaining > 0.f : now - area.firstSeen < area.effect.duration * 1000.f);
        });
        if (entityAlreadyDrawn)
            continue;
        const float time = 18.f - float(now >= smoke.started ? now - smoke.started : 0) * .001f;
        if (time <= 0.f)
            continue;
        constexpr ImU32 colour = IM_COL32(215, 230, 243, 240);
        ImVec2 previous{};
        bool previousVisible = false;
        for (int i = 0; i <= 40; ++i) {
            const float angle = 6.2831853f * i / 40.f;
            ImVec2 at{};
            const bool visible = project(
                {center.x + 144.f * std::cos(angle), center.y + 144.f * std::sin(angle), center.z + 3.f}, size, at);
            if (visible && previousVisible)
                OutlinedGrenadeLine(draw, previous, at, colour);
            previous = at;
            previousVisible = visible;
        }
        ImVec2 at{};
        if (project({center.x, center.y, center.z + 24.f}, size, at)) {
            char label[32]{};
            std::snprintf(label, sizeof(label), "Smoke  ~%.1fs", time);
            const auto text = ImGui::CalcTextSize(label);
            at.x -= text.x * .5f;
            draw->AddRectFilled({at.x - 7.f, at.y - 4.f}, {at.x + text.x + 7.f, at.y + text.y + 5.f},
                                IM_COL32(20, 17, 21, 224), 5.f);
            draw->AddText(at, colour, label);
            const float barY = at.y + text.y + 3.f;
            draw->AddLine({at.x, barY}, {at.x + text.x * time / 18.f, barY}, colour, 2.f);
        }
    }
    draw->PopClipRect();
}

void DrawLiveAreas(ImDrawList* draw, ImVec2 size, ULONGLONG now) {
    namespace gr = arctic::grenades;
    if (!base_ui::GrenadePredictionEnabled()) {
        ClearAreas();
        areaStatus = "Live areas: enable Grenade prediction";
        return;
    }
    // A respawn or map change briefly resolves the offset snapshot to null.
    // Clearing here would reset areaCursor to 1 and restart the scan, so keep
    // what is already drawn and wait for the snapshot to come back.
    if (!attachedOffsets) {
        areaStatus = "Live areas: waiting for offsets";
        return;
    }
    uintptr_t list = 0;
    int highest = 0, tick = -1;
    if (!read(client + kEntityList, list) || !list) {
        ClearAreas();
        areaStatus = "Live areas: entity list unavailable";
        return;
    }
    // Use the same bounded fallback as dropped-item discovery when the
    // reported high-water mark is absent or excludes active entries.
    if (!read(list + kHighestEntityIndex, highest) || highest < 1 || highest > 32767)
        highest = 0;
    highest = std::max(highest, 1024);
    const auto& globals = attachedOffsets->globals;
    auto clock = globals.find("dwNetworkGameClient"), ticks = globals.find("dwNetworkGameClient_clientTickCount");
    uintptr_t network = 0;
    if (clock != globals.end() && ticks != globals.end() && read(engine + clock->second, network) && network)
        read(network + ticks->second, tick);
    // The tick wobbles by a frame or two across a map load, and a strict
    // comparison wiped every area on that single frame. Only a real
    // regression means a new session.
    if (list != areaList || (tick >= 0 && areaTick >= 0 && tick + 64 < areaTick))
        ClearAreas();
    areaList = list;
    areaTick = tick;
    const auto started = std::chrono::steady_clock::now();
    for (int n = 0; n < 128; ++n) {
        if (areaCursor > highest)
            areaCursor = 1;
        const int index = areaCursor++;
        const auto entity = resolve(list, index);
        char name[64]{};
        if (entity && designerName(entity, name) && (!strcmp(name, "inferno") || TrailProjectile(name))) {
            if (areaCandidates.size() < 64 || areaCandidates.count(index))
                areaCandidates[index] = entity;
        } else
            areaCandidates.erase(index);
        if (std::chrono::steady_clock::now() - started > std::chrono::microseconds(600))
            break;
    }
    // Sample already discovered projectiles at render cadence (capped at ~66Hz).
    // No engine console commands, server flags or predicted samples are used.
    for (const auto& candidate : areaCandidates) {
        const auto entity = candidate.second;
        char name[64]{};
        uintptr_t node = 0;
        Vec3 position{};
        if (resolve(list, candidate.first) != entity || !designerName(entity, name) || !TrailProjectile(name) ||
            !read(entity + kScene, node) || !node || !read(node + kOrigin, position))
            continue;
        if (grenadeTrails.size() < 24 || grenadeTrails.count(candidate.first)) {
            auto& state = grenadeTrails[candidate.first];
            state.entity = entity;
            state.name = name;
            state.seen = now;
            state.trail.Observe({position.x, position.y, position.z}, now);
        }
    }
    if (now >= areaPoll) {
        areaPoll = now + 100;
        // A projectile that is gone left a landing behind. The last sampled
        // point is where it detonated, which is what the ring needs.
        for (auto it = grenadeTrails.begin(); it != grenadeTrails.end();) {
            char name[64]{};
            const bool alive = resolve(list, it->first) == it->second.entity && designerName(it->second.entity, name) &&
                               it->second.name == name;
            if (alive) {
                ++it;
                continue;
            }
            if (FireProjectile(it->second.name.c_str()) && !it->second.trail.points.empty() &&
                now - it->second.seen <= 1500) {
                if (molotovLandings.size() >= 16)
                    molotovLandings.erase(molotovLandings.begin());
                molotovLandings.push_back({it->second.trail.points.back(), it->second.seen, now + 7000});
            }
            it = grenadeTrails.erase(it);
        }
        std::map<uintptr_t, AreaVisual> next;
        int fireEntities = 0;
        std::string fireRejected, smokeRejected;
        for (auto it = areaCandidates.begin(); it != areaCandidates.end();) {
            char name[64]{};
            const auto entity = it->second;
            if (resolve(list, it->first) != entity || !designerName(entity, name) ||
                (strcmp(name, "inferno") && !TrailProjectile(name))) {
                it = areaCandidates.erase(it);
                continue;
            }
            const bool isFire = !strcmp(name, "inferno") || FireProjectile(name);
            if (!isFire && strcmp(name, "smokegrenade_projectile")) {
                ++it;
                continue;
            }
            // A thrown molotov carries no fire of its own: it keeps only its
            // trail, and the ring belongs to the landing spot.
            if (FireProjectile(name)) {
                ++it;
                continue;
            }
            if (isFire)
                ++fireEntities;
            const char* reason = nullptr;
            auto effect = gr::ReadLiveEffect(
                entity, !strcmp(name, "inferno") ? gr::EffectKind::Fire : gr::EffectKind::Smoke,
                attachedOffsets->fields,
                [&](uintptr_t address, void* out, size_t bytes) { return readRaw(address, out, bytes); }, &reason);
            if (!effect) {
                const auto& fields = attachedOffsets->fields;
                const auto tickField = fields.find(isFire ? "C_Inferno::m_nFireEffectTickBegin"
                                                          : "C_SmokeGrenadeProjectile::m_nSmokeEffectTickBegin");
                int begin = 0;
                std::uint8_t smokeStarted = 0;
                const auto smokeField = fields.find("C_SmokeGrenadeProjectile::m_bDidSmokeEffect");
                if (tickField != fields.end())
                    read(entity + tickField->second, begin);
                if (!isFire && smokeField != fields.end())
                    read(entity + smokeField->second, smokeStarted);
                uintptr_t node = 0;
                Vec3 origin{};
                if ((isFire || begin > 0 || smokeStarted == 1) && read(entity + kScene, node) && node &&
                    read(node + kOrigin, origin) && std::isfinite(origin.x) && std::isfinite(origin.y) &&
                    std::isfinite(origin.z)) {
                    gr::LiveEffect approximate{};
                    approximate.entity = entity;
                    approximate.kind = isFire ? gr::EffectKind::Fire : gr::EffectKind::Smoke;
                    approximate.center = {origin.x, origin.y, origin.z};
                    approximate.radius = isFire ? 150.f : 144.f;
                    approximate.duration = isFire ? 7.f : 18.f;
                    approximate.beginTick = begin;
                    effect = approximate;
                }
            }
            if (!effect && reason)
                (isFire ? fireRejected : smokeRejected) = reason;
            if (effect) {
                // With no burning patch there is no centre to average, so the
                // ring would land at the world origin. Pin it to the entity's
                // own origin until the first fire sample exists.
                if (effect->kind == gr::EffectKind::Fire && effect->radius < 1.f) {
                    uintptr_t node = 0;
                    Vec3 origin{};
                    if (read(entity + kScene, node) && node && read(node + kOrigin, origin) &&
                        std::isfinite(origin.x) && std::isfinite(origin.y) && std::isfinite(origin.z))
                        effect->center = {origin.x, origin.y, origin.z};
                }
                AreaVisual visual;
                visual.effect = *effect;
                const auto old = liveAreas.find(entity);
                // A projectile and the inferno it leaves behind are two states
                // of one index: restart the countdown at detonation instead of
                // inheriting the time the grenade spent in the air.
                const bool fresh = old == liveAreas.end() || (!old->second.landed && !strcmp(name, "inferno"));
                visual.firstSeen = fresh ? now : old->second.firstSeen;
                visual.landed = !strcmp(name, "inferno");
                const auto tickAtDiscovery = gr::RemainingEffect(*effect, tick);
                const float duration = std::max(effect->duration, isFire ? 7.f : 18.f);
                // A tick origin outside the effect's own duration is stale
                // (zeroed or reused entity), so fall back to first sighting.
                // Smoke additionally has to be near full at discovery: its tick
                // is stamped at the throw, which would otherwise shave the
                // flight time off an 18 s countdown.
                visual.useGameClock = tickAtDiscovery.known && tickAtDiscovery.remaining > 0.f &&
                                      tickAtDiscovery.remaining <= duration + 1.f &&
                                      (isFire || tickAtDiscovery.remaining >= duration - 1.f);
                const bool fire = effect->kind == gr::EffectKind::Fire;
                for (size_t n = 0; n < visual.perimeter.size(); ++n) {
                    const float angle = 6.2831853f * float(n) / float(visual.perimeter.size());
                    const float x = std::cos(angle), y = std::sin(angle);
                    gr::Vec3 edge = effect->center;
                    float radius = effect->radius;
                    if (fire && !effect->burning.empty()) {
                        // Use the outermost burning patch in this direction.
                        const auto patch =
                            std::max_element(effect->burning.begin(), effect->burning.end(),
                                             [&](auto a, auto b) { return a.x * x + a.y * y < b.x * x + b.y * y; });
                        if (patch != effect->burning.end())
                            edge = *patch;
                        radius = effect->patchRadius;
                    }
                    visual.perimeter[n] = {edge.x + x * radius, edge.y + y * radius, edge.z + 3.f};
                }
                next.emplace(entity, std::move(visual));
            }
            ++it;
        }
        liveAreas = std::move(next);
        const auto& f = attachedOffsets->fields;
        const bool smokeReady = f.count("C_SmokeGrenadeProjectile::m_bDidSmokeEffect") &&
                                f.count("C_SmokeGrenadeProjectile::m_vSmokeDetonationPos");
        const bool fireReady = f.count("C_Inferno::m_fireCount") && f.count("C_Inferno::m_firePositions") &&
                               f.count("C_Inferno::m_bFireIsBurning");
        areaStatus = "Live areas v9: smoke " + std::string(smokeReady ? "ready" : "schema missing") + ", fire " +
                     (fireReady ? "ready" : "schema missing") + " | tracked " + std::to_string(areaCandidates.size()) +
                     ", active " + std::to_string(liveAreas.size()) + ", trails " +
                     std::to_string(grenadeTrails.size()) + ", landings " + std::to_string(molotovLandings.size()) +
                     " | fire entities " + std::to_string(fireEntities) +
                     (fireRejected.empty() ? "" : " | fire: " + fireRejected) +
                     (smokeRejected.empty() ? "" : " | smoke: " + smokeRejected);
    }
    draw->PushClipRect(ImVec2(0, 0), size, true);
    for (auto it = grenadeTrails.begin(); it != grenadeTrails.end();) {
        const float opacity = it->second.trail.Opacity(now);
        if (opacity <= 0) {
            it = grenadeTrails.erase(it);
            continue;
        }
        const ImU32 selected = base_ui::GrenadePredictionColour();
        const ImU32 colour = (selected & ~IM_COL32_A_MASK) |
                             (unsigned(float((selected >> IM_COL32_A_SHIFT) & 255) * opacity) << IM_COL32_A_SHIFT);
        ImVec2 previous{};
        bool valid = false;
        for (const auto& p : it->second.trail.points) {
            ImVec2 screen{};
            const bool projected = project({p.x, p.y, p.z}, size, screen);
            if (projected && valid)
                OutlinedGrenadeLine(draw, previous, screen, colour);
            valid = projected;
            previous = screen;
        }
        ++it;
    }
    // One renderer per effect: DrawLiveEffect owns the ring, the sweep and the
    // countdown, so nothing is drawn twice and the timer cannot disagree
    // with the ring.
    static gr::EffectRenderStyle* effectPtr;
    if (!effectPtr) effectPtr = new gr::EffectRenderStyle();
    auto& effectStyle = *effectPtr;
    effectStyle.enabled = base_ui::GrenadePredictionEnabled();
    const gr::WorldToScreenFn effectProject = [&](gr::Vec3 world, ImVec2& out) {
        return project({world.x, world.y, world.z}, size, out);
    };
    for (const auto& entry : liveAreas) {
        const auto& effect = entry.second.effect;
        const bool smoke = effect.kind == gr::EffectKind::Smoke;
        const float duration = std::max(effect.duration, smoke ? 18.f : 7.f);
        // A countdown from the game clock that reads outside the effect's own
        // duration is stale; first sighting is the fallback.
        float remaining = -1.f;
        if (entry.second.useGameClock && areaTick >= 0) {
            const auto gameClock = gr::RemainingEffect(effect, areaTick);
            if (gameClock.known && gameClock.remaining > 0.0f && gameClock.remaining <= duration + 1.0f)
                remaining = gameClock.remaining;
        }
        if (remaining < 0.0f)
            remaining = duration - static_cast<float>(now - entry.second.firstSeen) / 1000.0f;
        // The cloud outlives the countdown by about half a second. Ring death
        // exactly on zero reads as a short timer, so hold the tail and cap the
        // displayed number at the real duration.
        if (smoke)
            remaining += 0.5f;
        remaining = std::min(remaining, duration);
        if (remaining <= 0.0f)
            continue;

        gr::EffectTimer effectTimer{};
        effectTimer.known = true;
        effectTimer.remaining = remaining;
        gr::DrawLiveEffect(effect, effectTimer, effectProject, effectStyle);
    }
    // Landing rings for molotovs whose inferno was never found. A real fire
    // area within reach supersedes the estimate.
    for (auto it = molotovLandings.begin(); it != molotovLandings.end();) {
        if (now >= it->expire) {
            it = molotovLandings.erase(it);
            continue;
        }
        bool covered = false;
        for (const auto& area : liveAreas) {
            if (area.second.effect.kind == gr::EffectKind::Fire) {
                if ((area.second.effect.center - it->position).length_sq() < 200.f * 200.f) {
                    covered = true;
                    break;
                }
                continue;
            }
            // Smoke puts the fire out; the countdown should not outlive it.
            if ((area.second.effect.center - it->position).length_sq() < 200.f * 200.f) {
                covered = true;
                break;
            }
        }
        if (!covered) {
            const float remaining = 7.f - static_cast<float>(now - it->at) / 1000.f;
            if (remaining > 0.f) {
                gr::LiveEffect estimate{};
                estimate.kind = gr::EffectKind::Fire;
                estimate.center = it->position;
                estimate.radius = 150.f;
                estimate.duration = 7.f;
                gr::EffectTimer timer{};
                timer.known = true;
                timer.remaining = remaining;
                gr::DrawLiveEffect(estimate, timer, effectProject, effectStyle);
            }
        }
        ++it;
    }
    draw->PopClipRect();
}

bool projectWorldBounds(const WorldWeapon& entity, const Vec3& origin, const ImVec2& size, ImVec2& min, ImVec2& max) {
    Vec3 low{}, high{};
    switch (entity.kind) {
    case 0:
        low = {-24, -6, -3};
        high = {24, 6, 8};
        break;
    case 3:
        low = {-10, -8, 0};
        high = {10, 8, 8};
        break;
    default:
        return false;
    }
    uintptr_t collision = 0;
    Vec3 actualLow{}, actualHigh{};
    auto validAxis = [](float a, float b) {
        return std::isfinite(a) && std::isfinite(b) && std::fabs(a) <= 512 && std::fabs(b) <= 512 && b - a > .01f &&
               b - a < 512;
    };
    if (read(entity.entity + kCollision, collision) && collision && read(collision + kBoundsMin, actualLow) &&
        read(collision + kBoundsMax, actualHigh) && validAxis(actualLow.x, actualHigh.x) &&
        validAxis(actualLow.y, actualHigh.y) && validAxis(actualLow.z, actualHigh.z)) {
        low = actualLow;
        high = actualHigh;
    }
    Vec3 angles{};
    if (!read(entity.node + kRotation, angles) || !std::isfinite(angles.x) || !std::isfinite(angles.y) ||
        !std::isfinite(angles.z) || std::fabs(angles.x) > 3600 || std::fabs(angles.y) > 3600 ||
        std::fabs(angles.z) > 3600)
        angles = {};
    constexpr float radians = 3.14159265f / 180.f;
    const float cp = std::cos(angles.x * radians), sp = std::sin(angles.x * radians);
    const float cy = std::cos(angles.y * radians), sy = std::sin(angles.y * radians);
    const float cr = std::cos(angles.z * radians), sr = std::sin(angles.z * radians);
    min = ImVec2(FLT_MAX, FLT_MAX);
    max = ImVec2(-FLT_MAX, -FLT_MAX);
    for (int i = 0; i < 8; ++i) {
        const Vec3 local{(i & 1) ? high.x : low.x, (i & 2) ? high.y : low.y, (i & 4) ? high.z : low.z};
        const Vec3 world{
            origin.x + cy * cp * local.x + (cy * sp * sr - sy * cr) * local.y + (cy * sp * cr + sy * sr) * local.z,
            origin.y + sy * cp * local.x + (sy * sp * sr + cy * cr) * local.y + (sy * sp * cr - cy * sr) * local.z,
            origin.z - sp * local.x + cp * sr * local.y + cp * cr * local.z};
        ImVec2 screen;
        if (!project(world, size, screen))
            return false;
        min.x = std::min(min.x, screen.x);
        min.y = std::min(min.y, screen.y);
        max.x = std::max(max.x, screen.x);
        max.y = std::max(max.y, screen.y);
    }
    return std::isfinite(min.x) && std::isfinite(min.y) && std::isfinite(max.x) && std::isfinite(max.y) &&
           max.x - min.x > 1 && max.y - min.y > 1 && max.x - min.x < size.x * 2 && max.y - min.y < size.y * 2 &&
           max.x >= 0 && max.y >= 0 && min.x <= size.x && min.y <= size.y;
}

// Direct in-process write. Game entity memory is already writable, so the
// VirtualProtect round trip that WriteProcessMemory performed is dropped.
// A read-only page now faults and returns false instead of succeeding.
template <class T> bool writeTint(uintptr_t address, const T& value) {
    if (!address)
        return false;
    __try {
        std::memcpy(reinterpret_cast<void*>(address), &value, sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool samePawn(uintptr_t pawn, const PawnIdentity& backup) {
    std::uint32_t handle = 0;
    return entityList && read(backup.controller + kPawnHandle, handle) && handle == backup.handle &&
           resolve(entityList, handle) == pawn;
}

// Requires tintMutex.
void clearTint() {
    for (const auto& item : tintBackups) {
        std::uint32_t current = 0;
        if (item.second.written && samePawn(item.first, item.second.identity) &&
            read(item.first + kRenderColour, current) && current == item.second.applied)
            writeTint(item.first + kRenderColour, item.second.original);
    }
    tintBackups.clear();
    tintStatus = "Model tint: off";
    tintProcess = nullptr;
}

// Requires tintMutex. `snapshot` and `team` are copies taken under
// stateMutex, so the render thread is never blocked on a tint write pass.
void updateTint(const base_ui::LiveEspSettings& settings, const std::vector<Player>& snapshot, int team) {
    if (!settings.experimentalTint) {
        if (tintProcess || !tintBackups.empty())
            clearTint();
        return;
    }
    tintProcess = GetCurrentProcess();

    for (auto it = tintBackups.begin(); it != tintBackups.end();) {
        const auto found = std::find_if(snapshot.begin(), snapshot.end(), [&](const Player& p) {
            return p.pawn == it->first && p.controller == it->second.identity.controller &&
                   p.pawnHandle == it->second.identity.handle && (!settings.teamCheck || p.team != team);
        });
        if (!settings.experimentalTint || found == snapshot.end() || !samePawn(it->first, it->second.identity)) {
            std::uint32_t current = 0;
            if (it->second.written && samePawn(it->first, it->second.identity) &&
                read(it->first + kRenderColour, current) && current == it->second.applied)
                writeTint(it->first + kRenderColour, it->second.original);
            it = tintBackups.erase(it);
        } else
            ++it;
    }

    bool tintFailed = false;
    if (settings.experimentalTint)
        for (const Player& p : snapshot) {
            if (settings.teamCheck && p.team == team)
                continue;
            auto it = tintBackups.find(p.pawn);
            if (it == tintBackups.end()) {
                TintBackup backup{};
                backup.identity.controller = p.controller;
                backup.identity.handle = p.pawnHandle;
                if (!samePawn(p.pawn, backup.identity) || !read(p.pawn + kRenderColour, backup.original)) {
                    tintFailed = true;
                    continue;
                }
                it = tintBackups.emplace(p.pawn, backup).first;
            }
            auto& backup = it->second;
            std::uint32_t current = 0;
            if (!samePawn(p.pawn, backup.identity) || !read(p.pawn + kRenderColour, current)) {
                tintFailed = true;
                continue;
            }
            if (current != settings.tintColour) {
                if (writeTint(p.pawn + kRenderColour, settings.tintColour)) {
                    backup.applied = settings.tintColour;
                    backup.written = true;
                } else
                    tintFailed = true;
            }
        }
    tintStatus = !settings.experimentalTint ? "Model tint: off"
                 : tintFailed               ? "Model tint: some reads or writes failed"
                 : tintBackups.empty()      ? "Model tint: ready, no players"
                                            : "Model tint: experimental writes active";
}

void runTintWorker() {
    while (true) {
        std::vector<Player> snapshot;
        int team = 0;
        base_ui::LiveEspSettings settings;
        bool enabled = false;
        {
            std::lock_guard<std::recursive_mutex> lock(stateMutex);
            settings = tintSettings;
            enabled = settings.experimentalTint && process != nullptr;
            if (enabled) {
                snapshot = players;
                team = localTeam;
            }
        }
        if (enabled) {
            std::lock_guard<std::recursive_mutex> tint(tintMutex);
            updateTint(settings, snapshot, team);
        }
        std::unique_lock<std::recursive_mutex> lock(stateMutex);
        tintWake.wait_for(lock, std::chrono::milliseconds(settings.experimentalTint ? 2 : 100),
                          [] { return tintWorkerStop; });
        if (tintWorkerStop)
            break;
    }
}
} // namespace

namespace esp_overlay {
std::string AimStatus() {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    return aimPaused ? "Paused | " + aimStatus : aimStatus;
}

void UpdateAim(HWND game, bool inputBlocked) {
    const auto settings = base_ui::GetLiveAimSettings();
    aimPaused = settings.enabled && inputBlocked;
    const bool validKey = settings.key >= ImGuiKey_NamedKey_BEGIN && settings.key <= ImGuiKey_MouseX2 &&
                          !(settings.key >= ImGuiKey_GamepadStart && settings.key < ImGuiKey_MouseLeft);
    const bool held = validKey && ImGui::IsKeyDown(settings.key);
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    auto stop = [&](const char* reason) {
        aimGate.Reset(held);
        aimLocalPawn = 0;
        aimStatus = reason;
    };
    if (!settings.enabled) {
        stop("Aimbot: disabled");
        return;
    }
    if (inputBlocked) {
        aimGate.Reset(held);
        aimLocalPawn = 0;
        return;
    }
    if (!validKey || !settings.players) {
        stop("Aimbot: choose an aim key and enable Target Players");
        return;
    }
    if (settings.hitboxes < 1 || settings.hitboxes > 31 || settings.mode < 0 || settings.mode > 1 ||
        !std::isfinite(settings.fov) || settings.fov < 1 || settings.fov > 180 || !std::isfinite(settings.smoothness) ||
        settings.smoothness < 1 || settings.smoothness > 10 || settings.hitboxPriority < 0 ||
        settings.hitboxPriority > 2 || !std::isfinite(settings.targetSwitchMargin) ||
        settings.targetSwitchMargin < 0.f || settings.targetSwitchMargin > 5.f) {
        stop("Aimbot: invalid settings");
        return;
    }
    const ULONGLONG now = GetTickCount64();
    if (!attach(game, now)) {
        aimGate.Reset(held);
        aimLocalPawn = 0;
        aimStatus = "Aimbot: " + status;
        return;
    }
    const auto offsets = attachedOffsets;
    if (!offsets || !offsets->espReady || attachedPid != GetCurrentProcessId()) {
        stop("Aimbot: resolved offsets for a supported build required");
        return;
    }
    const bool useIndexedBones = offsets->schemaLayout;
    auto field = [&](const char* name) {
        const auto it = offsets->fields.find(name);
        return it == offsets->fields.end() ? uintptr_t(0) : it->second;
    };
    const uintptr_t modelState = field("CSkeletonInstance::m_modelState");
    if (useIndexedBones && !modelState) {
        stop("Aimbot: skeleton schema unresolved");
        return;
    }
    const uintptr_t lifeOffset = field("C_BaseEntity::m_lifeState");
    const uintptr_t immunityOffset = field("C_CSPlayerPawn::m_bGunGameImmunity");
    if (!lifeOffset || !immunityOffset) {
        stop("Aimbot: life or immunity schema unresolved");
        return;
    }
    if (!kViewAngles || kViewAngles != offsets->Global("dwViewAngles")) {
        stop("Aimbot: view-angle binding unresolved");
        return;
    }
    if (now >= renderPollAt) {
        renderPollAt = now + 50;
        update();
    }
    uintptr_t local = 0, node = 0, list = 0;
    int health = 0;
    std::uint8_t life = 1, team = 0;
    Vec3 origin{};
    aim_core::Angles angles{};
    if (!entityList || !read(client + kEntityList, list) || list != entityList || !read(client + kLocalPawn, local) ||
        !local || !read(local + kScene, node) || !node || node != localNode || !read(local + kHealth, health) ||
        health <= 0 || health > 100 || !read(local + lifeOffset, life) || life != 0 || !read(local + kTeam, team) ||
        (team != 2 && team != 3) || !read(node + kOrigin, origin) || !read(client + kViewAngles, angles)) {
        stop("Aimbot: waiting for a live local player");
        return;
    }
    auto finite = [](Vec3 v) { return aim_core::Finite({v.x, v.y, v.z}); };
    if (!finite(origin) || !std::isfinite(angles.pitch) || !std::isfinite(angles.yaw) ||
        std::abs(angles.pitch) > 89.5f || std::abs(angles.yaw) > 360.f) {
        stop("Aimbot: invalid camera data");
        return;
    }
    const aim_core::Angles current{angles.pitch, aim_core::Wrap(angles.yaw)};
    const uintptr_t viewOffset = field("C_BaseModelEntity::m_vecViewOffset");
    Vec3 offset{};
    aim_core::Vec3 eye{};
    // CNetworkViewOffsetVector stores three quantized floats after a 16-byte header.
    if (viewOffset && read(local + viewOffset + 0x10, offset.x) && read(local + viewOffset + 0x18, offset.y) &&
        read(local + viewOffset + 0x20, offset.z) && finite(offset) && std::hypot(offset.x, offset.y) <= 32.f &&
        offset.z >= 16.f && offset.z <= 80.f) {
        eye = {origin.x + offset.x, origin.y + offset.y, origin.z + offset.z};
    } else {
        float cameraMatrix[16]{};
        if (!read(client + kViewMatrix, cameraMatrix)) {
            stop("Aimbot: eye position unavailable");
            return;
        }
        const auto camera = arctic::grenades::CameraFromViewProjection(cameraMatrix, {origin.x, origin.y, origin.z});
        if (!camera || aim_core::Error(current, {camera->angles.pitch, camera->angles.yaw}) > 5.f) {
            stop("Aimbot: waiting for a matching first-person camera");
            return;
        }
        eye = {camera->eye.x, camera->eye.y, camera->eye.z};
    }
    if (aimLocalPawn != local) {
        aimGate.Reset(held);
        aimLocalPawn = local;
    }
    if (!aimGate.Active(true, held, settings.mode)) {
        aimStatus = "Aimbot: waiting for aim key";
        return;
    }
    static const char* bones[] = {"head", "neck_0", "spine_2", "spine_0", "pelvis"};
    // Standard player rig indices for the build without a verified named-bone ABI.
    static constexpr int boneIndices[] = {6, 5, 4, 2, 0};
    const uintptr_t boneArrayOffset = useIndexedBones ? modelState + 0x80 : 0x1c0;
    aim_core::Selection selection(settings.fov * .5f, settings.targetLock ? aimGate.target : 0,
                                  settings.targetSwitchMargin);
    const Player* best = nullptr;
    aim_core::Angles desired{};
    int chosenHitbox = 0;
    for (const auto& candidate : players) {
        const auto preference = player_list::Get(candidate.steamId);
        if (preference.ignoreTarget)
            continue;
        std::uint32_t handle = 0;
        uintptr_t currentNode = 0, boneArray = 0;
        Vec3 position{}, point{};
        std::uint8_t dormant = 1, immune = 1, targetLife = 1, targetTeam = 0;
        int targetHealth = 0;
        if (!read(candidate.controller + kPawnHandle, handle) || handle != candidate.pawnHandle ||
            resolve(list, handle) != candidate.pawn || candidate.pawn == local ||
            !read(candidate.pawn + kScene, currentNode) || currentNode != candidate.node ||
            !read(currentNode + kDormant, dormant) || dormant || !read(candidate.pawn + kHealth, targetHealth) ||
            targetHealth <= 0 || targetHealth > 100 || !read(candidate.pawn + lifeOffset, targetLife) ||
            targetLife != 0 || !read(candidate.pawn + immunityOffset, immune) || immune != 0 ||
            !read(candidate.pawn + kTeam, targetTeam) ||
            !aim_core::TeamAllowed(settings.players, settings.enemiesOnly, settings.team, team, targetTeam) ||
            !read(currentNode + kOrigin, position) || !finite(position) ||
            !read(currentNode + boneArrayOffset, boneArray) || !boneArray)
            continue;
        float closest = selection.radius;
        float bestPreferredError = selection.radius;
        bool preferredFound = false;
        aim_core::Angles closestAngles{};
        int closestHitbox = -1;
        for (int i = 0; i < IM_ARRAYSIZE(bones); ++i) {
            if (!(settings.hitboxes & (1 << i)))
                continue;
            const int bone = useIndexedBones ? boneIndices[i]
                                             : NamedBone(candidate.pawn,
                                                         client + build_compatibility::fixedBoneLookupOffset, bones[i]);
            if (bone < 0 || !read(boneArray + uintptr_t(bone) * 32, point) || !finite(point) ||
                std::hypot(point.x - position.x, point.y - position.y, point.z - position.z) > 160.f)
                continue;
            aim_core::Angles target;
            if (!aim_core::LookAt(eye, {point.x, point.y, point.z}, target))
                continue;
            const float error = aim_core::Error(current, target);
            // Prioritise the selected group when an eligible bone is inside
            // the real FOV; fall back to nearest when that group is unavailable.
            if (!std::isfinite(error) || error >= selection.radius)
                continue;
            const bool preferred = (settings.hitboxPriority == 1 && i <= 1) || (settings.hitboxPriority == 2 && i >= 2);
            if (preferred && (!preferredFound || error < bestPreferredError)) {
                preferredFound = true;
                bestPreferredError = error;
                closest = error;
                closestAngles = target;
                closestHitbox = i;
            } else if (!preferredFound && error < closest) {
                closest = error;
                closestAngles = target;
                closestHitbox = i;
            }
        }
        // Preference changes ranking within the existing FOV/team gates.
        if (closestHitbox >= 0 &&
            selection.Consider(candidate.pawnHandle, closest * (preference.prioritiseTarget ? .70f : 1.f))) {
            best = &candidate;
            desired = closestAngles;
            chosenHitbox = closestHitbox;
        }
    }
    if (!best) {
        aimGate.ClearTarget();
        aimStatus = "Aimbot: no eligible target in FOV";
        return;
    }
    if (!aimGate.Ready(best->pawnHandle, now, settings.humanisation > 0.f ? 0 : settings.reactionDelay)) {
        aimStatus = "Aimbot: reaction delay";
        return;
    }
    // Recheck identity/liveness and the published offset snapshot before the sole write.
    uintptr_t currentLocal = 0;
    std::uint32_t handle = 0;
    int build = 0, targetHealth = 0;
    std::uint8_t targetLife = 1, immune = 1;
    aim_core::Angles latest{};
    if (runtime_offsets::Current() != offsets || !read(engine + kBuildNumber, build) || build != offsets->build ||
        !read(client + kLocalPawn, currentLocal) || currentLocal != local || !read(local + kHealth, health) ||
        health <= 0 || !read(local + lifeOffset, life) || life != 0 || !read(best->controller + kPawnHandle, handle) ||
        handle != best->pawnHandle || resolve(list, handle) != best->pawn ||
        !read(best->pawn + kHealth, targetHealth) || targetHealth <= 0 || !read(best->pawn + lifeOffset, targetLife) ||
        targetLife != 0 || !read(best->pawn + immunityOffset, immune) || immune != 0 ||
        !read(client + kViewAngles, latest) || !std::isfinite(latest.pitch) || !std::isfinite(latest.yaw) ||
        std::abs(latest.pitch) > 89.5f || std::abs(latest.yaw) > 360.f ||
        aim_core::Error({latest.pitch, aim_core::Wrap(latest.yaw)}, desired) > settings.fov * .5f) {
        stop("Aimbot: game state changed");
        return;
    }
    bool recoilUnavailable = false;
    if (settings.recoilControl && (settings.recoilX > 0.f || settings.recoilY > 0.f)) {
        aim_core::Angles punch{};
        recoilUnavailable = !ReadAimPunch(*offsets, local, punch);
        if (!recoilUnavailable)
            desired = aim_core::CompensateRecoil(desired, punch, settings.recoilX, settings.recoilY);
    }
    const auto next = aim_core::HumanisedSmooth({latest.pitch, aim_core::Wrap(latest.yaw)}, desired,
                                                settings.smoothness, ImGui::GetIO().DeltaTime, settings.humanisation);
    if (!std::isfinite(next.pitch) || !std::isfinite(next.yaw) ||
        !local_memory::Write(client + kViewAngles, &next, sizeof(next))) {
        stop("Aimbot: view-angle write unavailable");
        return;
    }
    aimStatus = std::string("Aimbot: tracking ") + bones[chosenHitbox];
    if (recoilUnavailable)
        aimStatus += " | recoil data unavailable";
}

void DrawRecoilVisual(HWND game) {
    const auto settings = base_ui::GetLiveAimSettings();
    // Lightweight visualisation of the configured angular aim cone.
    // Perspective depends on the active camera; this is a visual guide,
    // not a substitute for the runtime's true angular FOV check.
    if (settings.enabled && settings.showFovCircle && std::isfinite(settings.fov) && settings.fov >= 1.f &&
        settings.fov <= 180.f) {
        const ImVec2 screen = ImGui::GetIO().DisplaySize;
        const auto misc = base_ui::GetLiveMiscSettings();
        const float cameraFov = std::clamp(misc.fovEnabled ? misc.cameraFov : 90.f, 45.f, 140.f);
        constexpr float degToRad = 0.017453292519943295f;
        const float angle = std::min(settings.fov * .5f, 80.f) * degToRad;
        const float radius = screen.x * .5f * std::tan(angle) / std::tan(cameraFov * .5f * degToRad);
        if (screen.x > 0.f && screen.y > 0.f && std::isfinite(radius) && radius > 1.f &&
            radius < std::hypot(screen.x, screen.y)) {
            const ImVec2 center{screen.x * .5f, screen.y * .5f};
            ImVec4 accent = arctic_theme::Accent();
            accent.w = .72f;
            auto* canvas = ImGui::GetBackgroundDrawList();
            canvas->AddCircle(center, radius, IM_COL32(0, 0, 0, 110), 128, 2.5f);
            canvas->AddCircle(center, radius, ImGui::ColorConvertFloat4ToU32(accent), 128, 1.1f);
        }
    }
    if (!settings.recoilVisual || !(settings.recoilVisualColour & IM_COL32_A_MASK))
        return;
    aim_core::Angles view{}, punch{};
    float projection[16]{};
    {
        std::lock_guard<std::recursive_mutex> lock(stateMutex);
        if (!attach(game, GetTickCount64()) || !attachedOffsets)
            return;
        uintptr_t pawn = 0;
        int health = 0;
        if (!read(client + kLocalPawn, pawn) || !pawn || !read(pawn + kHealth, health) || health <= 0 || health > 100 ||
            !ReadAimPunch(*attachedOffsets, pawn, punch) || std::hypot(punch.pitch, punch.yaw) < .01f ||
            !read(client + kViewAngles, view) || !std::isfinite(view.pitch) || !std::isfinite(view.yaw) ||
            !read(client + kViewMatrix, projection))
            return;
    }
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    // Project directions without translation and measure the difference
    // so recoil already present in the rendered camera is not counted twice.
    const auto projectDirection = [&](aim_core::Angles angles, ImVec2& out) {
        constexpr float radians = 3.14159265f / 180.f;
        const float pitch = angles.pitch * radians, yaw = angles.yaw * radians;
        const Vec3 direction{std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), -std::sin(pitch)};
        const auto dot = [&](int i) {
            return projection[i] * direction.x + projection[i + 1] * direction.y + projection[i + 2] * direction.z;
        };
        const float w = dot(12);
        if (!std::isfinite(w) || w < .01f)
            return false;
        out = {dot(0) / w, -dot(4) / w};
        return std::isfinite(out.x) && std::isfinite(out.y);
    };
    ImVec2 base{}, shifted{};
    const aim_core::Angles recoiled =
        aim_core::ClampAngles({view.pitch + 2.f * punch.pitch, view.yaw + 2.f * punch.yaw});
    if (!projectDirection(view, base) || !projectDirection(recoiled, shifted))
        return;
    const ImVec2 center{(1.f + shifted.x - base.x) * size.x * .5f, (1.f + shifted.y - base.y) * size.y * .5f};
    if (center.x < 0 || center.x > size.x || center.y < 0 || center.y > size.y)
        return;
    auto* draw = ImGui::GetBackgroundDrawList();
    const ImU32 alpha = (settings.recoilVisualColour >> IM_COL32_A_SHIFT) * 225u / 255u;
    draw->AddCircle(center, 5.f, alpha << IM_COL32_A_SHIFT, 16, 3.f);
    draw->AddCircle(center, 5.f, settings.recoilVisualColour, 16, 1.5f);
}

#ifdef _WIN32
enum class TriggerCheck { Ready, NoHead, LowChance, Unavailable };
TriggerCheck CheckTriggerShot(const runtime_offsets::Snapshot& offsets, uintptr_t list, uintptr_t local,
                              const Player& target, const base_ui::LiveTriggerSettings& settings) {
    if (!settings.headOnly && settings.hitchance <= 0.f)
        return TriggerCheck::Ready;
    const auto field = [&](const char* name) {
        const auto it = offsets.fields.find(name);
        return it == offsets.fields.end() ? uintptr_t(0) : it->second;
    };
    const auto viewOffset = field("C_BaseModelEntity::m_vecViewOffset");
    uintptr_t localNode = 0, targetNode = 0;
    Vec3 origin{}, eyeOffset{}, targetOrigin{};
    aim_core::Angles view{}, punch{};
    const auto finite = [](Vec3 v) { return aim_core::Finite({v.x, v.y, v.z}); };
    if (!viewOffset || !read(local + kScene, localNode) || !localNode || !read(localNode + kOrigin, origin) ||
        !read(local + viewOffset + 0x10, eyeOffset.x) || !read(local + viewOffset + 0x18, eyeOffset.y) ||
        !read(local + viewOffset + 0x20, eyeOffset.z) || !finite(origin) || !finite(eyeOffset) ||
        std::hypot(eyeOffset.x, eyeOffset.y) > 32.f || eyeOffset.z < 16.f || eyeOffset.z > 80.f ||
        !read(target.pawn + kScene, targetNode) || !targetNode || targetNode != target.node ||
        !read(targetNode + kOrigin, targetOrigin) || !finite(targetOrigin) || !read(client + kViewAngles, view) ||
        !std::isfinite(view.pitch) || !std::isfinite(view.yaw))
        return TriggerCheck::Unavailable;
    if (ReadAimPunch(offsets, local, punch)) {
        view.pitch += 2.f * punch.pitch;
        view.yaw += 2.f * punch.yaw;
    }
    const Vec3 eye{origin.x + eyeOffset.x, origin.y + eyeOffset.y, origin.z + eyeOffset.z};
    Vec3 head{}, low{}, high{};
    if (settings.headOnly) {
        const auto modelState = field("CSkeletonInstance::m_modelState");
        uintptr_t bones = 0;
        const auto boneArrayOffset = offsets.schemaLayout ? modelState + 0x80 : uintptr_t(0x1c0);
        const int headBone = offsets.schemaLayout
                                 ? 6
                                 : NamedBone(target.pawn, client + build_compatibility::fixedBoneLookupOffset, "head");
        if ((offsets.schemaLayout && !modelState) || headBone < 0 || headBone > 255 ||
            !read(targetNode + boneArrayOffset, bones) || !bones || !read(bones + headBone * 32, head) ||
            !finite(head) ||
            std::hypot(head.x - targetOrigin.x, head.y - targetOrigin.y, head.z - targetOrigin.z) > 100.f)
            return TriggerCheck::Unavailable;
    } else {
        uintptr_t collision = 0;
        if (!read(target.pawn + kCollision, collision) || !collision || !read(collision + kBoundsMin, low) ||
            !read(collision + kBoundsMax, high) || !finite(low) || !finite(high) || low.x >= high.x ||
            low.y >= high.y || low.z >= high.z || high.x - low.x > 80.f || high.y - low.y > 80.f ||
            high.z - low.z > 100.f)
            return TriggerCheck::Unavailable;
    }
    constexpr float radians = 3.14159265359f / 180.f;
    const float pitch = view.pitch * radians, yaw = view.yaw * radians;
    const float cp = std::cos(pitch), sp = std::sin(pitch), cy = std::cos(yaw), sy = std::sin(yaw);
    const Vec3 forward{cp * cy, cp * sy, -sp}, right{-sy, cy, 0.f}, up{sp * cy, sp * sy, cp};
    const auto hits = [&](Vec3 ray) {
        if (settings.headOnly) {
            // Bone-centered approximation; do not offset it above the head.
            return trigger_core::RayHitsSphere({eye.x, eye.y, eye.z}, {ray.x, ray.y, ray.z}, {head.x, head.y, head.z},
                                               4.f);
        }
        const float starts[] = {eye.x - targetOrigin.x, eye.y - targetOrigin.y, eye.z - targetOrigin.z};
        const float directions[] = {ray.x, ray.y, ray.z};
        const float mins[] = {low.x, low.y, low.z}, maxs[] = {high.x, high.y, high.z};
        float entry = 0.f, exit = 8192.f;
        for (int i = 0; i < 3; ++i) {
            if (std::abs(directions[i]) < .00001f) {
                if (starts[i] < mins[i] || starts[i] > maxs[i])
                    return false;
                continue;
            }
            const float a = (mins[i] - starts[i]) / directions[i], b = (maxs[i] - starts[i]) / directions[i];
            entry = std::max(entry, std::min(a, b));
            exit = std::min(exit, std::max(a, b));
            if (entry > exit)
                return false;
        }
        return true;
    };
    if (settings.headOnly && !hits(forward))
        return TriggerCheck::NoHead;
    if (settings.hitchance <= 0.f)
        return TriggerCheck::Ready;
    const auto penaltyOffset = field("C_CSWeaponBase::m_fAccuracyPenalty");
    uintptr_t services = 0;
    std::uint32_t handle = 0;
    float penalty = 0.f;
    if (!penaltyOffset || !read(local + kWeaponServices, services) || !services ||
        !read(services + kActiveWeapon, handle) || !handle || handle == 0xffffffffu)
        return TriggerCheck::Unavailable;
    const auto weapon = resolve(list, handle);
    if (!weapon || !read(weapon + penaltyOffset, penalty) || !std::isfinite(penalty) || penalty < 0.f || penalty > 1.f)
        return TriggerCheck::Unavailable;
    const float chance = trigger_core::EstimatedChance(penalty, [&](float x, float y) {
        return hits({forward.x + x * right.x + y * up.x, forward.y + x * right.y + y * up.y,
                     forward.z + x * right.z + y * up.z});
    });
    return chance >= settings.hitchance ? TriggerCheck::Ready : TriggerCheck::LowChance;
}
#endif

std::string TriggerStatus() {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    return triggerPaused ? "Paused | " + triggerStatus : triggerStatus;
}

// Release the click even if frame presentation pauses after a press.
void MaintainTriggerInput() {
#ifdef _WIN32
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    if (triggerReleaseAt && GetTickCount64() >= triggerReleaseAt)
        ReleaseTriggerInput();
#endif
}

void UpdateTrigger(HWND game, bool inputBlocked) {
#ifdef _WIN32
    const auto settings = base_ui::GetLiveTriggerSettings();
    const bool validKey = settings.key >= ImGuiKey_NamedKey_BEGIN && settings.key <= ImGuiKey_MouseX2 &&
                          settings.key != ImGuiKey_MouseLeft &&
                          !(settings.key >= ImGuiKey_GamepadStart && settings.key < ImGuiKey_MouseLeft);
    const bool held = validKey && ImGui::IsKeyDown(settings.key);
    const ULONGLONG now = GetTickCount64();
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    auto stop = [&](const char* reason) {
        triggerGate.Reset(held);
        triggerLocalPawn = 0;
        triggerStatus = reason;
    };
    const bool paused = inputBlocked || GetForegroundWindow() != game;
    triggerPaused = settings.enabled && paused;
    const bool blocked = !settings.enabled || paused;
    if (triggerReleaseAt && (blocked || now >= triggerReleaseAt)) {
        if (!ReleaseTriggerInput()) {
            stop("Triggerbot: fire release failed");
            return;
        }
        if (!blocked)
            return;
    }
    if (!settings.enabled) {
        stop("Triggerbot: disabled");
        return;
    }
    if (paused) {
        triggerGate.Reset(held);
        triggerLocalPawn = 0;
        return;
    }
    if (triggerReleaseAt)
        return;
    if (!validKey) {
        stop("Triggerbot: choose a key other than Mouse 1");
        return;
    }
    if (!std::isfinite(settings.delay) || settings.delay < 0.f || settings.delay > 500.f) {
        stop("Triggerbot: invalid delay");
        return;
    }
    if (!attach(game, now) || !attachedOffsets || !attachedOffsets->espReady) {
        stop("Triggerbot: waiting for supported runtime offsets");
        return;
    }
    const auto offsets = attachedOffsets;
    const auto indexOffset = offsets->fields.find("C_CSPlayerPawn::m_iIDEntIndex");
    const auto lifeOffset = offsets->fields.find("C_BaseEntity::m_lifeState");
    const auto immunityOffset = offsets->fields.find("C_CSPlayerPawn::m_bGunGameImmunity");
    if (indexOffset == offsets->fields.end() || lifeOffset == offsets->fields.end() ||
        immunityOffset == offsets->fields.end() || !indexOffset->second || !lifeOffset->second ||
        !immunityOffset->second) {
        stop("Triggerbot: crosshair schema unresolved");
        return;
    }
    uintptr_t local = 0;
    int health = 0;
    std::uint8_t team = 0, life = 1;
    if (!read(client + kLocalPawn, local) || !local || !read(local + kHealth, health) || health <= 0 || health > 100 ||
        !read(local + kTeam, team) || (team != 2 && team != 3) || !read(local + lifeOffset->second, life) ||
        life != 0) {
        stop("Triggerbot: waiting for a live local player");
        return;
    }
    if (triggerLocalPawn != local) {
        triggerGate.Reset(held);
        triggerLocalPawn = local;
    }
    if (!triggerGate.Active(true, held, settings.mode)) {
        triggerStatus = "Triggerbot: waiting for trigger key";
        return;
    }
    if (GetAsyncKeyState(VK_LBUTTON) & 0x8000) {
        triggerGate.ClearTarget();
        triggerStatus = "Triggerbot: manual fire";
        return;
    }
    if (now >= triggerPollAt) {
        triggerPollAt = now + 20;
        update();
    }
    uintptr_t list = 0;
    int index = 0;
    if (!entityList || !read(client + kEntityList, list) || list != entityList ||
        !read(local + indexOffset->second, index) || index <= 0 || index > 0x7fff) {
        triggerGate.ClearTarget();
        triggerStatus = "Triggerbot: no enemy under crosshair";
        return;
    }
    const auto target = resolve(list, static_cast<unsigned>(index));
    const auto player =
        std::find_if(players.begin(), players.end(), [target](const Player& p) { return p.pawn == target; });
    std::uint32_t handle = 0;
    std::uint8_t targetTeam = 0, immune = 1;
    int targetHealth = 0;
    if (!target || player == players.end() || player_list::Get(player->steamId).ignoreTarget ||
        !read(player->controller + kPawnHandle, handle) || handle != player->pawnHandle ||
        resolve(list, handle) != target || !read(target + kTeam, targetTeam) || (targetTeam != 2 && targetTeam != 3) ||
        targetTeam == team || !read(target + kHealth, targetHealth) || targetHealth <= 0 || targetHealth > 100 ||
        !read(target + lifeOffset->second, life) || life != 0 || !read(target + immunityOffset->second, immune) ||
        immune != 0) {
        triggerGate.ClearTarget();
        triggerStatus = "Triggerbot: no eligible enemy under crosshair";
        return;
    }
    if (!std::isfinite(settings.hitchance) || settings.hitchance < 0.f || settings.hitchance > 100.f) {
        stop("Triggerbot: invalid hit chance");
        return;
    }
    // Reaction time belongs to the eligible target. A transient head/spread
    // rejection must not restart it; the shot still has to pass right now.
    const bool delayReady = triggerGate.Ready(handle, now, static_cast<int>(std::ceil(settings.delay)));
    const auto shot = CheckTriggerShot(*offsets, list, local, *player, settings);
    if (shot != TriggerCheck::Ready) {
        triggerStatus = shot == TriggerCheck::NoHead      ? "Triggerbot: crosshair outside head"
                        : shot == TriggerCheck::LowChance ? "Triggerbot: below estimated hit chance"
                                                          : "Triggerbot: aim or accuracy data unavailable";
        return;
    }
    if (!delayReady) {
        triggerStatus = "Triggerbot: fire delay";
        return;
    }
    uintptr_t latestLocal = 0;
    int latestIndex = 0, build = 0;
    if (runtime_offsets::Current() != offsets || !read(engine + kBuildNumber, build) || build != offsets->build ||
        !read(client + kLocalPawn, latestLocal) || latestLocal != local ||
        !read(local + indexOffset->second, latestIndex) || latestIndex != index || GetForegroundWindow() != game ||
        (GetAsyncKeyState(VK_LBUTTON) & 0x8000)) {
        triggerGate.ClearTarget();
        triggerStatus = "Triggerbot: game or input changed";
        return;
    }
    if (SendTriggerInput(MOUSEEVENTF_LEFTDOWN)) {
        triggerReleaseAt = now + 10;
        triggerGate.ClearTarget();
        triggerStatus = "Triggerbot: fired";
    } else {
        triggerGate.ClearTarget();
        triggerStatus = "Triggerbot: fire input unavailable";
    }
#else
    (void)game;
    (void)inputBlocked;
#endif
}

bool ChamsTargets(std::vector<ChamsTarget>& output) {
    const auto settings = base_ui::GetLiveEspSettings();
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    output.clear();
    if (!process || !settings.enabled || !entityList || !localNode)
        return false;
    Vec3 local{};
    if (!read(localNode + kOrigin, local))
        return false;
    for (const auto& p : players) {
        if (settings.teamCheck && p.team == localTeam)
            continue;
        if (!player_list::AllowEsp(p.steamId))
            continue;
        Vec3 pos{};
        if (!read(p.node + kOrigin, pos))
            continue;
        const float dx = pos.x - local.x, dy = pos.y - local.y, dz = pos.z - local.z;
        const float distance = std::sqrt(dx * dx + dy * dy + dz * dz) * 0.0254f;
        // Chams follows available player models, independently of the ESP label range.
        if (!std::isfinite(distance))
            continue;
        output.push_back({p.pawn, p.controller, p.pawnHandle});
    }
    return true;
}

void RefreshAimWeapon() {
    // Resolve from the current snapshot even if Global and ESP are disabled;
    // an enabled category override must be able to activate on a weapon switch.
    const auto offsets = base_ui::HasAimConfigurations() ? runtime_offsets::Current()
                                                         : std::shared_ptr<const runtime_offsets::Snapshot>{};
    uintptr_t pawn = 0, services = 0, list = 0, chunk = 0, weapon = 0, identity = 0, nameAddress = 0;
    std::uint32_t handle = 0;
    char name[64]{};
    auto field = [&](const char* key) { return offsets ? offsets->OptionalField(key) : uintptr_t(0); };
    const auto serviceField = field("C_BasePlayerPawn::m_pWeaponServices"),
               activeField = field("CPlayer_WeaponServices::m_hActiveWeapon");
    const auto identityField = field("CEntityInstance::m_pEntity"),
               nameField = field("CEntityIdentity::m_designerName");
    // Profile selection runs before ESP or Aim establishes its attachment.
    const auto readLocal = [](uintptr_t address, auto& value) { return readRaw(address, &value, sizeof(value)); };
    bool resolved =
        offsets && offsets->client && serviceField && activeField && identityField && nameField &&
        offsets->Global("dwLocalPlayerPawn") && offsets->Global("dwEntityList") &&
        readLocal(offsets->client + offsets->Global("dwLocalPlayerPawn"), pawn) && pawn &&
        readLocal(pawn + serviceField, services) && services && readLocal(services + activeField, handle) && handle &&
        handle != 0xffffffffu && readLocal(offsets->client + offsets->Global("dwEntityList"), list) && list &&
        readLocal(list + 16 + 8 * ((handle & 0x7fff) >> 9), chunk) && chunk &&
        readLocal(chunk + kEntityStride * (handle & 511), weapon) && weapon &&
        readLocal(weapon + identityField, identity) && identity && readLocal(identity + nameField, nameAddress) &&
        nameAddress && readRaw(nameAddress, name, sizeof(name) - 1);
    base_ui::SetAimWeaponCategory(resolved ? name : "");
    static uintptr_t previousWeapon = 0;
    static std::uint32_t previousHandle = 0;
    static int previousSource = 0;
    const int source = base_ui::AimConfigurationSource();
    if (previousWeapon != (resolved ? weapon : 0) || previousHandle != (resolved ? handle : 0) ||
        previousSource != source) {
        std::lock_guard<std::recursive_mutex> lock(stateMutex);
        aimGate.Reset(false);
        triggerGate.Reset(false);
        aimLocalPawn = triggerLocalPawn = 0;
        ReleaseTriggerInput();
        previousWeapon = resolved ? weapon : 0;
        previousHandle = resolved ? handle : 0;
        previousSource = source;
    }
}

void DrawSoundMarkers(ImDrawList* draw, ImVec2 size, ULONGLONG now) {
    sound_esp::Settings settings;
    const auto markers = sound_esp::Snapshot(now, settings);
    for (unsigned i = 0; i < markers.count; ++i) {
        const auto& marker = markers.entries[i];
        if ((marker.enemy && !settings.enemies) || (!marker.enemy && !settings.friendly))
            continue;
        const float age = float(now - marker.time) * .001f;
        const float radius = sound_esp::Radius(age), opacity = sound_esp::Opacity(age);
        ImU32 colour = marker.enemy ? settings.enemyColour : settings.friendlyColour;
        const unsigned alpha = unsigned(float((colour >> IM_COL32_A_SHIFT) & 255) * opacity);
        colour = (colour & ~IM_COL32_A_MASK) | (alpha << IM_COL32_A_SHIFT);
        if (!alpha)
            continue;
        ImVec2 points[32][2];
        bool valid = true;
        for (int segment = 0; segment <= 31; ++segment) {
            const float angle = 6.28318530718f * segment / 31.f;
            const Vec3 lower{marker.origin.x + std::cos(angle) * radius, marker.origin.y + std::sin(angle) * radius,
                             marker.origin.z - 1.f};
            const Vec3 upper{lower.x, lower.y, marker.origin.z + 1.f};
            if (!project(lower, size, points[segment][0]) || !project(upper, size, points[segment][1])) {
                valid = false;
                break;
            }
        }
        if (!valid)
            continue;
        for (int segment = 1; segment <= 31; ++segment)
            draw->AddQuadFilled(points[segment - 1][0], points[segment - 1][1], points[segment][1], points[segment][0],
                                colour);
    }
}

static void DrawSpectators() {
    std::vector<std::string> rows{"Spectators"};
    const auto observerPawn =
        attachedOffsets ? attachedOffsets->OptionalField("CCSPlayerController::m_hObserverPawn") : 0;
    const auto observerServices =
        attachedOffsets ? attachedOffsets->OptionalField("C_BasePlayerPawn::m_pObserverServices") : 0;
    auto observerTarget =
        attachedOffsets ? attachedOffsets->OptionalField("C_Player_ObserverServices::m_hObserverTarget") : 0;
    if (attachedOffsets && !observerTarget)
        observerTarget = attachedOffsets->OptionalField("CPlayer_ObserverServices::m_hObserverTarget");
    uintptr_t local = 0, list = 0;
    if (!process) {
        rows.emplace_back("Waiting for game data");
    } else if (!observerPawn || !observerServices || !observerTarget) {
        rows.emplace_back("Waiting for observer schema");
    } else if (read(client + kEntityList, list) && list && read(client + kLocalPawn, local) && local) {
        for (unsigned i = 1; i <= 64; ++i) {
            const auto controller = resolve(list, i);
            std::uint32_t handle = 0, target = 0;
            uintptr_t services = 0;
            if (!controller || !read(controller + observerPawn, handle) || handle == 0xffffffffu)
                continue;
            const auto pawn = resolve(list, handle);
            if (!pawn || pawn == local || !read(pawn + observerServices, services) || !services ||
                !read(services + observerTarget, target) || target == 0xffffffffu || resolve(list, target) != local)
                continue;
            char name[128]{};
            if (readRaw(controller + kPlayerName, name, sizeof(name) - 1) && name[0]) {
                rows.emplace_back(name);
            }
        }
        if (rows.size() == 1)
            rows.emplace_back("No spectators");
    } else
        rows.emplace_back("Waiting for local player");
    const auto* viewport = ImGui::GetMainViewport();
    const float lineHeight = ImGui::GetTextLineHeightWithSpacing();
    float width = 0.f;
    for (const auto& row : rows)
        width = std::max(width, ImGui::CalcTextSize(row.c_str()).x);
    width = std::min(width + 38.f, std::max(1.f, viewport->Size.x - 2.f * base_ui::WatermarkInset));
    const float height = 22.f + ImGui::GetTextLineHeight() + lineHeight * (rows.size() - 1);
    ImVec2 panel;
    if (hud_placement::Place("##ArcticSpectatorHudDrag", width, height,
            arctic_menu::spectatorHudX, arctic_menu::spectatorHudY,
            ImGui::GetIO().MouseDrawCursor, false, panel))
        arctic_menu::profileSaved = false;
    hud_placement::spectatorFrame = ImGui::GetFrameCount();
    hud_placement::spectatorLeft = panel.x;
    hud_placement::spectatorRight = panel.x + width;
    hud_placement::spectatorTop = panel.y;
    hud_placement::spectatorBottom = panel.y + height;
    ImDrawList* panelDraw = ImGui::GetForegroundDrawList();
    base_ui::DrawWatermarkPanel(panelDraw, panel, width, height);
    panelDraw->PushClipRect(panel, ImVec2(panel.x + width - 10.f, panel.y + height), true);
    float y = panel.y + 11.f;
    const ImU32 textColor = ImGui::ColorConvertFloat4ToU32(arctic_theme::Text());
    for (const auto& row : rows) {
        panelDraw->AddText(ImVec2(panel.x + 23.f, y), textColor, row.c_str());
        y += lineHeight;
    }
    panelDraw->PopClipRect();
}

static void DrawWeaponScoreboard() {
    if (!entityList || !(GetAsyncKeyState(VK_TAB) & 0x8000))
        return;
    const auto* viewport = ImGui::GetMainViewport();
    const float lineHeight = ImGui::GetTextLineHeightWithSpacing();
    const float width = 260.f;
    const ImVec2 at(viewport->Pos.x + viewport->Size.x - width - base_ui::WatermarkInset,
                    viewport->Pos.y + viewport->Size.y * .3f);
    struct Row {
        std::string name, weapon;
    };
    std::vector<Row> rows;
    for (const auto& p : players) {
        uintptr_t services = 0;
        std::uint32_t handle = 0;
        char name[64]{};
        if (!read(p.pawn + kWeaponServices, services) || !services || !read(services + kActiveWeapon, handle) ||
            handle == 0xffffffffu)
            continue;
        const auto weapon = resolve(entityList, handle);
        if (!weapon || !designerName(weapon, name) || std::strncmp(name, "weapon_", 7) != 0 || !name[7])
            continue;
        auto label = UppercaseLabel(name + 7);
        std::replace(label.begin(), label.end(), '_', ' ');
        rows.push_back({UppercaseLabel(p.name), name + 7});
    }
    if (rows.empty())
        return;
    const auto maxRows = static_cast<size_t>(std::max(1.f, (viewport->Size.y * .7f - 45.f) / lineHeight));
    const auto count = std::min(rows.size(), maxRows);
    const float height = 22.f + lineHeight * (count + 1);
    auto* draw = ImGui::GetForegroundDrawList();
    base_ui::DrawWatermarkPanel(draw, at, width, height);
    draw->PushClipRect(at, {at.x + width - 10.f, at.y + height}, true);
    const float x = at.x + 23.f;
    float y = at.y + 11.f;
    draw->AddText({x, y}, IM_COL32_WHITE, "Equipped weapons");
    for (size_t i = 0; i < count; ++i) {
        y += lineHeight;
        draw->AddText({x, y}, ImGui::GetColorU32(arctic_theme::Text()), rows[i].name.c_str());
        const char glyph = csgo_icons::Glyph(rows[i].weapon);
        if (glyph && csgo_icons::font &&
            csgo_icons::font->IsGlyphInFont(static_cast<ImWchar>(static_cast<unsigned char>(glyph)))) {
            const char icon[] = {glyph, 0};
            const float size = 18.f;
            const float advance = csgo_icons::font->CalcTextSizeA(size, 10000.f, 0.f, icon).x;
            draw->AddText(csgo_icons::font, size, {at.x + width - advance - 14.f, y},
                          ImGui::GetColorU32(arctic_theme::Accent()), icon);
        } else {
            const auto label = UppercaseLabel(rows[i].weapon);
            const float advance = ImGui::CalcTextSize(label.c_str()).x;
            draw->AddText({at.x + width - advance - 14.f, y}, IM_COL32_WHITE, label.c_str());
        }
    }
    draw->PopClipRect();
}

static void PublishBrowserRadar() {
    // Match the existing 20 Hz player refresh without serialising on every Present().
    static ULONGLONG nextPublish = 0;
    const ULONGLONG now = GetTickCount64();
    if (now < nextPublish)
        return;
    nextPublish = now + 50;
    const auto gameState = Gsi().Snapshot();
    const std::string mapName = gameState.map == "Unavailable" ? "" : gameState.map;
    nlohmann::json snapshot{
        {"status", "Live top-down positions"}, {"map", mapName}, {"sequence", now},
        {"players", nlohmann::json::array()}};
    uintptr_t local = 0;
    read(client + kLocalPawn, local);
    for (const auto& player : players) {
        if (player.health <= 0 || !std::isfinite(player.pos.x) || !std::isfinite(player.pos.y) ||
            !std::isfinite(player.pos.z))
            continue;
        snapshot["players"].push_back({{"id", player.pawnHandle},
                                       {"name", std::string(player.name)},
                                       {"x", player.pos.x},
                                       {"y", player.pos.y},
                                       {"z", player.pos.z},
                                       {"team", player.team},
                                       {"health", player.health},
                                       {"local", player.pawn == local}});
    }
    Gsi().PublishRadar(snapshot.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace));
}

void Render(HWND game) {
    RefreshAimWeapon();
    const ULONGLONG now = GetTickCount64();
    CheckCollisionMesh(now);
    const base_ui::LiveEspSettings settings = base_ui::GetLiveEspSettings();
    const bool showSpectators = base_ui::SpectatorListEnabled();
    const bool showBrowserRadar = base_ui::GetLiveMiscSettings().browserRadar;
    const bool showScoreboard = base_ui::WeaponScoreboardEnabled() && game && GetForegroundWindow() == game &&
                                (GetAsyncKeyState(VK_TAB) & 0x8000);
    native_radar::Configure(settings.radar);
    if (!settings.enabled) {
        std::lock_guard<std::recursive_mutex> lock(stateMutex);
        tintSettings.experimentalTint = false;
        {
            std::lock_guard<std::recursive_mutex> tint(tintMutex);
            clearTint();
        }
        status = "ESP: disabled";
        trajectoryStatus = "Trajectory: enable ESP first";
        if (showSpectators || showScoreboard || showBrowserRadar || player_list::PageVisible()) {
            const bool attached = attach(game, now);
            if ((showScoreboard || showBrowserRadar || player_list::PageVisible()) && attached && now >= renderPollAt) {
                renderPollAt = now + 50;
                update();
            }
            if (showBrowserRadar && attached)
                PublishBrowserRadar();
            if (showSpectators)
                DrawSpectators();
            if (showScoreboard && attached)
                DrawWeaponScoreboard();
            // Keep the attach/update reason visible on the Player List page
            // instead of masking it with "disabled".
            if (player_list::PageVisible())
                status = "List: " + status;
        } else if (!base_ui::HasAimConfigurations()) {
            disconnect();
            retryAt = 0;
        }
        return;
    }

    if (previousFrame && now >= previousFrame)
        frameMs = float(now - previousFrame);
    previousFrame = now;
    {
        std::lock_guard<std::recursive_mutex> lock(stateMutex);
        if (!attach(game, now)) {
            tintSettings.experimentalTint = false;
            return;
        }
        if (now >= renderPollAt) {
            renderPollAt = now + 50;
            update();
        }
        if (showBrowserRadar)
            PublishBrowserRadar();
        tintSettings = settings;
        if (!settings.experimentalTint && tintProcess) {
            std::lock_guard<std::recursive_mutex> tint(tintMutex);
            clearTint();
        }
        if ((settings.experimentalTint) && !tintWorker.joinable()) {
            tintWorkerStop = false;
            tintWorker = std::thread(runTintWorker);
        }
    }

    tintWake.notify_one();

    if (settings.droppedWeapons || settings.hostages || settings.droppedBomb) {
        if (now >= worldPollAt) {
            updateWeapons();
            worldPollAt = now + (weaponCursor == 1 ? 250 : 16);
        }
    }
    // Weapon ESP being off must not zero the shared refresh deadline, or
    // update() runs every frame instead of at its 50ms cadence.
    else {
        ClearWeapons();
        worldPollAt = 0;
    }

    // Refresh the camera each frame; player polling remains throttled.
    float currentView[16]{};
    bool currentViewValid = false;

    if (read(client + kViewMatrix, currentView)) {
        bool valid = true;
        for (float v : currentView)
            if (!std::isfinite(v)) {
                valid = false;
                break;
            }
        if (valid) {
            std::copy(currentView, currentView + 16, matrix);
            currentViewValid = true;
        }
    }

    const ImVec2 size = ImGui::GetIO().DisplaySize;

    Vec3 localPosition{};

    const bool haveLocal = read(localNode + kOrigin, localPosition) && localNode && std::isfinite(localPosition.x) &&
                           std::isfinite(localPosition.y) && std::isfinite(localPosition.z);

    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    if (currentViewValid && haveLocal)
        DrawSoundMarkers(draw, size, now);

    int projected = 0;

    Vec3 viewAngles{};

    const bool haveViewAngles = read(client + kViewAngles, viewAngles) && std::isfinite(viewAngles.x) &&
                                std::isfinite(viewAngles.y) && std::isfinite(viewAngles.z) &&
                                std::abs(viewAngles.x) <= 89.5f && std::abs(viewAngles.y) <= 360.0f;

    // Use live velocity when available; the position samples are a fallback.
    if (haveLocal) {
        if (!lastLocalSampleAt) {
            lastLocalSample = localPosition;
            lastLocalSampleAt = now;
            localThrowVelocity = {};
        } else if (now > lastLocalSampleAt && now - lastLocalSampleAt >= 24) {
            const ULONGLONG delta = now - lastLocalSampleAt;
            Vec3 target{};
            if (delta <= 200) {
                const float invDt = 1000.0f / float(delta);
                const Vec3 v{(localPosition.x - lastLocalSample.x) * invDt,
                             (localPosition.y - lastLocalSample.y) * invDt,
                             (localPosition.z - lastLocalSample.z) * invDt};
                const float speedSq = v.x * v.x + v.y * v.y + v.z * v.z;
                if (std::isfinite(speedSq) && speedSq <= 400.0f * 400.0f)
                    target = v;
            }
            // Keep the fallback stable over short position samples.
            const float alpha = 1.0f - std::exp(-float(delta) / 45.0f);
            localThrowVelocity.x += (target.x - localThrowVelocity.x) * alpha;
            localThrowVelocity.y += (target.y - localThrowVelocity.y) * alpha;
            localThrowVelocity.z += (target.z - localThrowVelocity.z) * alpha;
            lastLocalSample = localPosition;
            lastLocalSampleAt = now;
        }
    } else {
        localThrowVelocity = {};
        lastLocalSampleAt = 0;
    }

    const auto throwCamera =
        haveLocal && currentViewValid
            ? arctic::grenades::CameraFromViewProjection(matrix, {localPosition.x, localPosition.y, localPosition.z})
            : std::optional<arctic::grenades::CameraPose>{};
    // Mesh loading occurs off-thread; the main render loop only polls status.
    uintptr_t heldGrenade = 0;
    const auto heldKind = base_ui::GrenadePredictionEnabled() ? equippedGrenade(&heldGrenade) : std::nullopt;
    // Local-floor fallback explicitly lacks map walls and obstacles.
    if (!base_ui::GrenadePredictionEnabled()) {
        trajectoryStatus = "Trajectory: disabled (Visuals > World)";
    } else if (!haveLocal || (!haveViewAngles && !throwCamera) || !currentViewValid) {
        trajectoryStatus = "Trajectory: waiting for player position / view angles";
    } else if (const auto kind = heldKind) {
        namespace gr = arctic::grenades;
        const gr::Angles rawAngles =
            throwCamera ? throwCamera->angles : gr::Angles{viewAngles.x, viewAngles.y, viewAngles.z};
        // Prefer one render-camera snapshot; only the release offset is
        // estimated. Invalid/third-person cameras use the player-eye fallback.
        gr::Vec3 eye =
            throwCamera ? throwCamera->eye : gr::Vec3{localPosition.x, localPosition.y, localPosition.z + 64.0f};
        if (!throwCamera && attachedOffsets) {
            const auto view = attachedOffsets->OptionalField("C_BaseModelEntity::m_vecViewOffset");
            uintptr_t pawn = 0;
            Vec3 offset{};
            if (view && read(client + kLocalPawn, pawn) && pawn && read(pawn + view + 0x10, offset.x) &&
                read(pawn + view + 0x18, offset.y) && read(pawn + view + 0x20, offset.z) &&
                aim_core::Finite({offset.x, offset.y, offset.z}) && std::abs(offset.x) <= 32 &&
                std::abs(offset.y) <= 32 && offset.z >= 16 && offset.z <= 80)
                eye = {localPosition.x + offset.x, localPosition.y + offset.y, localPosition.z + offset.z};
        }

        Vec3 liveVelocity{};
        if (attachedOffsets) {
            const auto offset = attachedOffsets->fields.find("C_BaseEntity::m_vecAbsVelocity");
            uintptr_t pawn = 0;
            if (offset != attachedOffsets->fields.end() && offset->second && read(client + kLocalPawn, pawn) && pawn &&
                read(pawn + offset->second, liveVelocity) &&
                std::hypot(liveVelocity.x, liveVelocity.y, liveVelocity.z) < 4000.f)
                localThrowVelocity = liveVelocity;
        }
        float baseThrowSpeed = gr::DefaultThrowSpeed(*kind);
        if (attachedOffsets && heldGrenade) {
            const auto subclass = attachedOffsets->OptionalField("C_BaseEntity::m_nSubclassID");
            const auto speedField = attachedOffsets->OptionalField("CCSWeaponBaseVData::m_flThrowVelocity");
            const auto nameField = attachedOffsets->OptionalField("CCSWeaponBaseVData::m_szName");
            uintptr_t data = 0, nameAddress = 0;
            float speed = 0;
            char dataName[64]{}, entityName[64]{};
            if (subclass && speedField && nameField && read(heldGrenade + subclass + 8, data) && data &&
                read(data + nameField, nameAddress) && nameAddress &&
                readRaw(nameAddress, dataName, sizeof(dataName) - 1) && designerName(heldGrenade, entityName) &&
                std::strcmp(dataName, entityName) == 0 && read(data + speedField, speed) && std::isfinite(speed) &&
                speed >= 15.f && speed <= 10000.f)
                baseThrowSpeed = speed;
        }
        float throwStrength = 1.f;
        bool strengthKnown = false;
        if (attachedOffsets && heldGrenade) {
            const auto strengthField = attachedOffsets->OptionalField("C_BaseCSGrenade::m_flThrowStrength");
            const auto pinField = attachedOffsets->OptionalField("C_BaseCSGrenade::m_bPinPulled");
            std::uint8_t pin = 0;
            float value = 1.f;
            if (pinField && read(heldGrenade + pinField, pin) && pin == 1 && strengthField &&
                read(heldGrenade + strengthField, value) && std::isfinite(value) && value >= 0 && value <= 1) {
                throwStrength = value;
                strengthKnown = true;
            }
        }
        const gr::Vec3 inherited{localThrowVelocity.x, localThrowVelocity.y, localThrowVelocity.z};
        const ImU32 arcColour = base_ui::GrenadePredictionColour();
        const auto trajectoryStyle = base_ui::GetLiveGrenadeStyle();
        gr::Trajectory trajectory;
        {
            gr::CollisionProvider collision;
            if (collisionMesh) {
                const auto mesh = collisionMesh;
                // Deterministic geometry budget lives in TraceSphere. Wall-clock
                // expiry made identical throws flicker under unrelated CPU load.
                collision.hull = [mesh](gr::Vec3 a, gr::Vec3 b, float radius) -> std::optional<gr::TraceResult> {
                    return mesh->TraceSphere(a, b, radius);
                };
            } else
                collision = gr::MakeLocalFloorProvider(localPosition.z);
            const auto launch = gr::PrepareThrow(eye, rawAngles, baseThrowSpeed, throwStrength, inherited, collision);
            if (launch)
                trajectory = gr::Simulate(launch->position, launch->velocity, *kind, collision);
            else
                trajectory.reason = gr::EndReason::TraceUnavailable;
        }

        int drawn = 0;
        ImVec2 previous{};
        bool havePrevious = false;
        float distanceAlongPath = 0.f;
        constexpr float markerSpacing = 180.f;
        const float markerTravel = float(now % 600) * markerSpacing / 600.f;
        float nextMarker = markerTravel;
        for (size_t i = 0; i < trajectory.points.size(); ++i) {
            const gr::Vec3& point = trajectory.points[i];
            if (i > 0) {
                const auto& start = trajectory.points[i - 1];
                const auto delta = point - start;
                const float length = delta.length();
                while (length > 0.f && nextMarker <= distanceAlongPath + length) {
                    const auto sample = start + delta * ((nextMarker - distanceAlongPath) / length);
                    ImVec2 marker{};
                    if (project({sample.x, sample.y, sample.z}, size, marker) && marker.x >= 0.f &&
                        marker.x <= size.x && marker.y >= 0.f && marker.y <= size.y) {
                        draw->AddCircleFilled(marker, 5.f, IM_COL32(15, 12, 16, 230), 12);
                        draw->AddCircleFilled(marker, 3.f, arcColour, 12);
                    }
                    nextMarker += markerSpacing;
                }
                distanceAlongPath += length;
            }
            ImVec2 screen{};
            const bool projected = project({point.x, point.y, point.z}, size, screen);
            // Preserve the smoothing patch's viewport segment clipping.
            if (projected && havePrevious) {
                ImVec2 a = previous, b = screen;
                const float dx = b.x - a.x, dy = b.y - a.y;
                float t0 = 0.0f, t1 = 1.0f;
                const auto clip = [&](float p, float q) -> bool {
                    if (std::abs(p) < 1.0e-6f)
                        return q >= 0.0f;
                    const float t = q / p;
                    if (p < 0.0f)
                        t0 = std::max(t0, t);
                    else
                        t1 = std::min(t1, t);
                    return t0 <= t1;
                };
                if (clip(-dx, a.x) && clip(dx, size.x - a.x) && clip(-dy, a.y) && clip(dy, size.y - a.y)) {
                    const ImVec2 clippedA(a.x + t0 * dx, a.y + t0 * dy);
                    const ImVec2 clippedB(a.x + t1 * dx, a.y + t1 * dy);
                    const auto alpha = static_cast<ImU32>(((arcColour >> IM_COL32_A_SHIFT) & 255u) * .60f);
                    const ImU32 track = (arcColour & ~IM_COL32_A_MASK) | (alpha << IM_COL32_A_SHIFT);
                    if (trajectoryStyle.glow) {
                        const ImU32 glow = (arcColour & ~IM_COL32_A_MASK) | ((alpha / 4) << IM_COL32_A_SHIFT);
                        draw->AddLine(clippedA, clippedB, glow, trajectoryStyle.thickness + 5.f);
                    }
                    OutlinedGrenadeLine(draw, clippedA, clippedB, track, trajectoryStyle.thickness);
                    ++drawn;
                }
            }
            havePrevious = projected;
            if (projected)
                previous = screen;
        }
        draw->PushClipRect(ImVec2(0, 0), size, true);
        if (trajectoryStyle.bounces)
            for (const auto& bounce : trajectory.bounces) {
                ImVec2 screen{};
                if (!project({bounce.x, bounce.y, bounce.z}, size, screen))
                    continue;
                draw->AddCircleFilled(screen, 4.5f, IM_COL32(15, 12, 16, 230), 12);
                draw->AddCircle(screen, 3.5f, arcColour, 12, 1.5f);
            }
        const bool detonated = trajectory.reason == gr::EndReason::Detonated;
        const float effectRadius = detonated ? gr::PreviewRadius(*kind) : 0.f;
        if (detonated) {
            const auto end = trajectory.end_pos;
            ImVec2 screen{};
            if (project({end.x, end.y, end.z}, size, screen)) {
                if (trajectoryStyle.endpoint) {
                    draw->AddCircle(screen, 7.f, IM_COL32(15, 12, 16, 230), 20, 3.f);
                    draw->AddCircle(screen, 7.f, arcColour, 20, 1.5f);
                }
                if (trajectoryStyle.flightTime) {
                    char time[32];
                    std::snprintf(time, sizeof(time), "%.2f s", trajectory.duration);
                    esp_style::OutlinedLabel(draw, ImGui::GetFont(), 12.f, time, screen.x, screen.y + 12.f, arcColour,
                                             1.f);
                }
            }
            if (effectRadius > 0.f) {
                constexpr int segments = 48;
                constexpr float fullTurn = 6.283185307f;
                for (int i = 0; i < segments; i += 2) {
                    const float startAngle = fullTurn * i / segments;
                    const float stopAngle = fullTurn * (i + 1) / segments;
                    ImVec2 a{}, b{};
                    if (project({end.x + std::cos(startAngle) * effectRadius,
                                 end.y + std::sin(startAngle) * effectRadius, end.z + 2.f},
                                size, a) &&
                        project({end.x + std::cos(stopAngle) * effectRadius, end.y + std::sin(stopAngle) * effectRadius,
                                 end.z + 2.f},
                                size, b))
                        OutlinedGrenadeLine(draw, a, b, arcColour);
                }
            }
        }
        draw->PopClipRect();
        const std::string collisionLabel = collisionMesh ? "hash-matched static physics OBJ (estimated simulation)"
                                                         : "local-floor ONLY (approx; no walls)";
        trajectoryStatus = std::string("Trajectory: ") + grenadeLabel(*kind) + " " + collisionLabel + " | strength " +
                           std::to_string(int(throwStrength * 100.f)) + (strengthKnown ? "%" : "% (estimated)") +
                           " | bounces: " + std::to_string(trajectory.bounces.size()) +
                           (drawn ? " | preview" : " | outside view") +
                           (effectRadius > 0.f ? std::string(" | ") + gr::RadiusLabel(*kind) : "") +
                           (trajectory.reason == gr::EndReason::TraceUnavailable ? " | trace unavailable" : "") +
                           (!collisionMesh ? " | " + collisionError : "");
    } else {
        trajectoryStatus = "Trajectory: equip a grenade to preview";
    }

    // Live areas are drawn whenever the camera is usable. The pass keeps
    // running while the view is invalid so areaCursor keeps advancing;
    // only the previously drawn rings are dropped in that case.
    DrawLiveAreas(draw, size, now);
    if (!currentViewValid) {
        liveAreas.clear();
        grenadeTrails.clear();
    }

    if (showSpectators)
        DrawSpectators();
    if (showScoreboard)
        DrawWeaponScoreboard();
    int worldTags = 0;
    std::string worldSkip;
    for (const WorldWeapon& weapon : weapons) {
        std::uint8_t dormant = 0;
        Vec3 pos{};
        // The menu owns the three presentation modes. Hostages retain their toggle.
        const int worldMode = weapon.kind == 2 ? (settings.hostages ? 1 : 0) : base_ui::GetWorldLabelMode(weapon.kind);
        if (worldMode == 0) {
            worldSkip = weapon.name + ": display disabled";
            continue;
        }

        if (resolve(weaponList, weapon.slot) != weapon.entity ||
            ((weapon.kind == 0 || weapon.kind == 3) && !IsUnownedWeapon(weapon.entity, weaponList)) ||
            !read(weapon.node + kDormant, dormant) || dormant || !read(weapon.node + kOrigin, pos) ||
            !std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z)) {
            worldSkip = weapon.name + ": ownership or scene state";
            continue;
        }

        if (haveLocal && settings.maxDistance > 0.f) {
            const float dx = pos.x - localPosition.x, dy = pos.y - localPosition.y, dz = pos.z - localPosition.z;
            if (std::sqrt(dx * dx + dy * dy + dz * dz) * 0.0254f > settings.maxDistance) {
                worldSkip = weapon.name + ": out of range";
                continue;
            }
        }
        ImVec2 screen;

        if (!project(pos, size, screen) || screen.x < 0 || screen.x > size.x || screen.y < 0 || screen.y > size.y) {
            worldSkip = weapon.name + ": off screen";
            continue;
        }
        const ImU32 colour = weapon.kind == 2   ? settings.hostageColour
                             : weapon.kind == 3 ? settings.bombColour
                                                : settings.weaponWorldColour;
        ImVec2 boxMin, boxMax;
        float tagTop = screen.y;
        if (projectWorldBounds(weapon, pos, size, boxMin, boxMax)) {
            if (weapon.kind == 2)
                esp_style::Box2D(draw, boxMin, boxMax, colour);
            screen.x = (boxMin.x + boxMax.x) * .5f;
            tagTop = boxMin.y;
        }
        std::string label = weapon.name;
        if (weapon.kind == 0)
            std::replace(label.begin(), label.end(), '_', ' ');
        if (weapon.kind != 2)
            label = UppercaseLabel(std::move(label));
        if (weapon.kind == 2) {
            // Keep the current hostage presentation unchanged.
            const ImVec2 measure = ImGui::CalcTextSize(label.c_str());
            draw->AddText(ImVec2(screen.x - measure.x * .5f, tagTop), colour, label.c_str());
        } else {
            ++worldTags;
            esp_style::WorldTag(draw, esp_style::LabelFont(), 12.f, label.c_str(), screen.x, tagTop - 4.f, colour, worldMode,
                                csgo_icons::font, csgo_icons::Glyph(weapon.kind == 3 ? "c4" : label), 1.f,
                                ImGui::GetColorU32(arctic_theme::Accent()));
        }
    }

    for (const Player& p : players) {
        if (settings.teamCheck && p.team == localTeam)
            continue;
        if (!player_list::AllowEsp(p.steamId))
            continue;

        Vec3 position{};

        if (!read(p.node + kOrigin, position) || !std::isfinite(position.x) || !std::isfinite(position.y) ||
            !std::isfinite(position.z))
            continue;
        float distanceMetres = 0.f;

        if (haveLocal) {
            const float dx = position.x - localPosition.x, dy = position.y - localPosition.y,
                        dz = position.z - localPosition.z;
            distanceMetres = std::sqrt(dx * dx + dy * dy + dz * dz) * 0.0254f;
            if (settings.maxDistance > 0.f && distanceMetres > settings.maxDistance)
                continue;
        }

        auto& m = motion[p.node];

        if (!m.initialized) {
            m.pos = position;
            m.changed = now;
            m.initialized = true;
        } else {
            float dx = position.x - m.pos.x, dy = position.y - m.pos.y, dz = position.z - m.pos.z;
            float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (distance > 0.01f && now > m.changed) {
                float dt = float(now - m.changed) / 1000.f;
                sampleMs = float(now - m.changed);
                float speed = distance / dt;
                if (dt <= 0.2f && speed <= 400.f)
                    m.velocity = {dx / dt, dy / dt, dz / dt};
                else
                    m.velocity = {};
                m.pos = position;
                m.changed = now;
            }
            if (now - m.changed > 100)
                m.velocity = {};
        }

        m.seen = now;

        float horizon = std::clamp(predictionMs, 0.f, 50.f) / 1000.f;

        position.x += m.velocity.x * horizon;
        position.y += m.velocity.y * horizon;

        position.z += m.velocity.z * horizon;

        ImVec2 feet, head;
        Vec3 top = position;
        top.z += 72.f;

        float feetDepth = 0.f;
        const bool feetProjected = project(position, size, feet, &feetDepth);
        const bool offscreen = !feetProjected || feet.x < 0.f || feet.x > size.x || feet.y < 0.f || feet.y > size.y;
        if (settings.offscreenArrows && offscreen && haveViewAngles && haveLocal) {
            const float direction =
                std::atan2(position.y - localPosition.y, position.x - localPosition.x) * 57.2957795131f - viewAngles.y;
            esp_style::OffscreenArrow(draw, size, direction, settings.offscreenColour, settings.offscreenArrowSize,
                                      settings.offscreenDistance ? distanceMetres : -1.f);
        }
        if (!feetProjected || (settings.offscreenArrows && offscreen))
            continue;
        if (settings.snapLines && (settings.snapColour & IM_COL32_A_MASK)) {
            const float originY =
                settings.snapOrigin == 1 ? size.y * .5f : (settings.snapOrigin == 2 ? 1.f : size.y - 1.f);
            const ImVec2 start(size.x * .5f, originY);
            visual_enhancements::Line(draw, start, feet, IM_COL32(0, 0, 0, 180), settings.snapStyle, 3.f);
            visual_enhancements::Line(draw, start, feet, settings.snapColour, settings.snapStyle);
        }
        float headDepth = 0.f;
        if (!project(top, size, head, &headDepth))
            continue;

        const float height = feet.y - head.y;

        if (height < 4 || height > size.y * 2)
            continue;

        if (head.x >= 0 && head.x <= size.x && feet.y >= 0 && head.y <= size.y)
            ++projected;

        const float half = height * .23f;

        const ImVec2 a(head.x - half, head.y);

        const ImVec2 b(head.x + half, feet.y);

        if (glow::studioGlow.enabled) {
            glow::Target glowTarget{};
            glowTarget.min = a;
            glowTarget.max = b;
            glowTarget.zTop = headDepth;
            glowTarget.zBottom = feetDepth;
            glow::submit(glowTarget);
        }

        // 2D box draw
        const ImU32 accent =
            settings.healthBoxColour ? esp_style::HealthBoxColour(p.health, settings.boxColour) : settings.boxColour;

        if (settings.box2d) {
            if (settings.boxGlow)
                esp_style::SoftBoxGlow(draw, a, b, accent, settings.boxGlowStrength,
                                       settings.boxStyle == 2 ? 6.f : 0.f);
            visual_enhancements::Box(draw, a, b, accent, settings.boxStyle, 1.f,
                                     settings.boxFill ? settings.boxFillColour : 0,
                                     std::clamp(settings.boxThickness, .5f, 4.f));
        }

        ImFont* labelFont = esp_style::LabelFont();
        const float labelScale = std::clamp((b.y - a.y) / 100.f, 0.65f, 1.25f);
        const float labelSize = 12.f * labelScale;

        esp_layout::Rect layoutBox{a, b};
        if (settings.box3d) {
            ImVec2 corners[8];
            bool valid[8];
            for (int i = 0; i < 8; ++i) {
                const Vec3 corner{position.x + (i & 1 ? 16.f : -16.f), position.y + (i & 2 ? 16.f : -16.f),
                                  position.z + (i & 4 ? 72.f : 0.f)};
                valid[i] = project(corner, size, corners[i]);
            }
            if (!settings.box2d && std::all_of(std::begin(valid), std::end(valid), [](bool v) { return v; })) {
                esp_layout::Rect projectedBox{corners[0], corners[0]};
                for (const auto& corner : corners) {
                    projectedBox.min.x = std::min(projectedBox.min.x, corner.x);
                    projectedBox.min.y = std::min(projectedBox.min.y, corner.y);
                    projectedBox.max.x = std::max(projectedBox.max.x, corner.x);
                    projectedBox.max.y = std::max(projectedBox.max.y, corner.y);
                }
                const float width = projectedBox.max.x - projectedBox.min.x;
                const float projectedHeight = projectedBox.max.y - projectedBox.min.y;
                if (width > 1.f && width <= size.x * 2.f && projectedHeight > 1.f && projectedHeight <= size.y * 2.f)
                    layoutBox = projectedBox;
            }
            if (settings.boxFill)
                esp_style::FillBox3D(draw, corners, valid, settings.boxFillColour);
            static constexpr int edges[][2] = {{0, 1}, {0, 2}, {1, 3}, {2, 3}, {4, 5}, {4, 6},
                                               {5, 7}, {6, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
            for (const auto& edge : edges)
                if (valid[edge[0]] && valid[edge[1]]) {
                    const float width = std::clamp(settings.boxThickness, .5f, 4.f);
                    if (settings.boxGlow) {
                        const unsigned alpha = unsigned(std::clamp(
                            36.f * settings.boxGlowStrength * float((accent >> IM_COL32_A_SHIFT) & 255u) / 255.f, 0.f,
                            255.f));
                        draw->AddLine(corners[edge[0]], corners[edge[1]],
                                      (accent & ~IM_COL32_A_MASK) | (alpha << IM_COL32_A_SHIFT), width + 6.f);
                    }
                    draw->AddLine(corners[edge[0]], corners[edge[1]], IM_COL32(0, 0, 0, 220), width + 2.f);
                    draw->AddLine(corners[edge[0]], corners[edge[1]], accent, width);
                }
        }

        int armor = 0;
        if (settings.armorBar && attachedOffsets) {
            const auto offset = attachedOffsets->OptionalField("C_CSPlayerPawn::m_ArmorValue");
            if (!offset || !read(p.pawn + offset, armor) || armor < 0 || armor > 100)
                armor = 0;
        }
        const float actualHealth = float(std::clamp(p.health, 0, 100));
        const float actualArmor = float(std::clamp(armor, 0, 100));
        // Follow value changes with frame-rate-independent easing (~250 ms
        // for most of the transition). Each pawn animates independently.
        // Snap on first observation or after a long gap to avoid stale bars.
        if (!m.barsInitialized || !m.barsUpdated || now < m.barsUpdated || now - m.barsUpdated > 750) {
            m.shownHealth = actualHealth;
            m.shownArmor = actualArmor;
            m.barsInitialized = true;
        } else {
            const float dt = std::min(float(now - m.barsUpdated) * .001f, .05f);
            const float blend = 1.f - std::exp(-12.f * dt);
            m.shownHealth += (actualHealth - m.shownHealth) * blend;
            m.shownArmor += (actualArmor - m.shownArmor) * blend;
            if (std::abs(actualHealth - m.shownHealth) < .1f)
                m.shownHealth = actualHealth;
            if (std::abs(actualArmor - m.shownArmor) < .1f)
                m.shownArmor = actualArmor;
        }
        m.barsUpdated = now;
        const bool showArmor = settings.armorBar && (armor > 0 || m.shownArmor > .1f);
        const float conceptScale = esp_style::DynamicLabelScale(layoutBox.max.y-layoutBox.min.y);
        const auto bars = esp_layout::PlaceBars(layoutBox, settings.layout, settings.health, showArmor, 1.f, settings.barStyle == 3, conceptScale, settings.barValues, settings.armorBarStyle, settings.armorBarValues);
        if (settings.barStyle == 3 || settings.armorBarStyle == 3) visual_enhancements::DrawConceptTracks(draw, bars);
        if (settings.health)
            visual_enhancements::LayoutBar(draw, bars.bounds[esp_layout::Health], bars.edges[esp_layout::Health],
                                           m.shownHealth, settings.healthColour, settings.barStyle, settings.barValues,
                                           settings.layout[esp_layout::Health].scale * (settings.barStyle == 3 ? conceptScale : 1.f), true);
        if (showArmor)
            visual_enhancements::LayoutBar(draw, bars.bounds[esp_layout::Armor], bars.edges[esp_layout::Armor],
                                           m.shownArmor, settings.armorColour, settings.armorBarStyle, settings.armorBarValues,
                                           settings.layout[esp_layout::Armor].scale * (settings.armorBarStyle == 3 ? conceptScale : 1.f), false);
        const float layoutHeight = layoutBox.max.y - layoutBox.min.y;
        const float layoutCenterX = (layoutBox.min.x + layoutBox.max.x) * .5f;
        std::optional<esp_layout::Rect> nameBounds;
        bool headCircleDrawn = false;
        if ((settings.skeleton || settings.headCircle || settings.viewDirection) && attachedOffsets &&
            attachedPid == GetCurrentProcessId()) {
            const bool indexed = attachedOffsets->schemaLayout;
            const auto modelState = attachedOffsets->OptionalField("CSkeletonInstance::m_modelState");
            const uintptr_t cacheOffset = indexed ? (modelState ? modelState + 0x80 : 0) : 0x1c0;
            uintptr_t cache = 0;
            if (cacheOffset && read(p.node + cacheOffset, cache) && cache) {
                std::array<int, 17> indices{};
                for (std::size_t i = 0; i < indices.size(); ++i) {
                    const auto& joint = skeleton_esp::joints[i];
                    indices[i] =
                        indexed ? joint.index
                                : NamedBone(p.pawn, client + build_compatibility::fixedBoneLookupOffset, joint.name);
                }
                const auto pose = skeleton_esp::Read(cache, {position.x, position.y, position.z}, indices,
                                                     [&](uintptr_t address, void* output, std::size_t bytes) {
                                                         return readRaw(address, output, bytes);
                                                     });
                const auto screen = [&](int joint, ImVec2& result) {
                    const auto q = pose.points[joint];
                    return pose.valid[joint] && project({q.x, q.y, q.z}, size, result);
                };
                ImVec2 head{};
                if (settings.headCircle && screen(4, head)) {
                    esp_style::HeadCircle(draw, head, height, settings.headCircleColour, settings.headCircleSize);
                    headCircleDrawn = true;
                }
                if (settings.skeleton) {
                    const float thickness = std::clamp(settings.skeletonThickness, .5f, 4.f);
                    for (const auto& link : skeleton_esp::links) {
                        ImVec2 from{}, to{};
                        if (!pose.Link(link[0], link[1]) || !screen(link[0], from) || !screen(link[1], to))
                            continue;
                        draw->AddLine(from, to, IM_COL32(0, 0, 0, 180), thickness + 1.6f);
                        draw->AddLine(from, to, settings.skeletonColour, thickness);
                    }
                    if (settings.skeletonJoints)
                        for (int i = 0; i < 17; ++i) {
                            ImVec2 at{};
                            if (!screen(i, at))
                                continue;
                            draw->AddCircleFilled(at, 3.2f, IM_COL32(0, 0, 0, 195), 12);
                            draw->AddCircleFilled(at, 1.8f, settings.jointsColour, 12);
                        }
                }
                const auto eyeAngles = attachedOffsets->OptionalField("C_CSPlayerPawn::m_angEyeAngles");
                Vec3 angles{};
                if (settings.viewDirection && pose.valid[4] && eyeAngles && read(p.pawn + eyeAngles, angles) &&
                    aim_core::Finite({angles.x, angles.y, angles.z}) && std::abs(angles.x) <= 90.f &&
                    std::abs(angles.y) <= 360.f) {
                    const auto end =
                        skeleton_esp::ViewEnd(pose.points[4], angles.x, angles.y, settings.viewDirectionLength);
                    ImVec2 from{}, to{};
                    if (screen(4, from) && project({end.x, end.y, end.z}, size, to)) {
                        draw->AddLine(from, to, IM_COL32(0, 0, 0, 180), 3.f);
                        draw->AddLine(from, to, settings.viewDirectionColour, 1.4f);
                    }
                }
            }
        }
        if (settings.headCircle && !headCircleDrawn && attachedOffsets) {
            const auto viewOffset = attachedOffsets->OptionalField("C_BaseModelEntity::m_vecViewOffset");
            Vec3 eye{};
            ImVec2 eyeScreen;
            if (viewOffset && read(p.pawn + viewOffset + 0x10, eye.x) && read(p.pawn + viewOffset + 0x18, eye.y) &&
                read(p.pawn + viewOffset + 0x20, eye.z) && std::isfinite(eye.x) && std::isfinite(eye.y) &&
                std::abs(eye.x) <= 32.f && std::abs(eye.y) <= 32.f && eye.z >= 16.f && eye.z <= 80.f &&
                project({position.x + eye.x, position.y + eye.y, position.z + eye.z}, size, eyeScreen))
                esp_style::HeadCircle(draw, eyeScreen, height, settings.headCircleColour, settings.headCircleSize);
        }
        if (settings.name) {
            const auto& layout = settings.layout[esp_layout::Name];
            const auto name = UppercaseLabel(p.name);
            const float nameScale = layout.scale * esp_style::DynamicLabelScale(layoutHeight);
            const float textSize = esp_style::PlayerLabelSize * nameScale;
            const float x = layoutCenterX + layout.x * layoutHeight;
            const float top = layoutBox.min.y + 3.f * labelScale + layout.y * layoutHeight;
            const float width = esp_style::LabelFont(true)->CalcTextSizeA(textSize, FLT_MAX, 0, name.c_str()).x + 14.f * nameScale;
            nameBounds = esp_layout::PlaceLabel(
                layoutBox, bars, layout,
                {{x - width * .5f, top - textSize - 14.f * nameScale}, {x + width * .5f, top - 7.f * nameScale}},
                1.f);
            auto& rect = *nameBounds;
            const float centreX = (layoutBox.min.x + layoutBox.max.x) * .5f;
            rect.min.x = centreX - width * .5f;
            rect.max.x = centreX + width * .5f;
            esp_style::PlayerName(draw, esp_style::LabelFont(true), textSize, name.c_str(), centreX,
                                  rect.min.y + 3.f * nameScale, settings.nameColour,
                                  settings.nameAccent, nameScale);
        }

        // A single compact information strip below the player.
        // Each enabled item contributes one segment, never a second box.
        if (settings.playerStatus && attachedOffsets) {
            std::vector<const char*> flags;
            const auto addFlag = [&](bool enabled, const char* field, const char* label) {
                const auto offset = attachedOffsets->OptionalField(field);
                std::uint8_t value = 0;
                if (enabled && offset && read(p.pawn + offset, value) && value == 1)
                    flags.push_back(label);
            };
            addFlag(settings.statusDefusing, "C_CSPlayerPawn::m_bIsDefusing", "DEFUSING");
            addFlag(settings.statusScoped, "C_CSPlayerPawn::m_bIsScoped", "SCOPED");
            const auto flashTime = attachedOffsets->OptionalField("C_CSPlayerPawnBase::m_flFlashBangTime");
            const auto flash =
                flashTime ? flashTime : attachedOffsets->OptionalField("C_CSPlayerPawn::m_flFlashDuration");
            float duration = 0;
            if (settings.statusFlashed && flash && read(p.pawn + flash, duration) && std::isfinite(duration) &&
                duration > 0 && duration <= 10.f)
                flags.push_back("FLASHED");
            const auto reload = attachedOffsets->OptionalField("C_CSWeaponBase::m_bInReload");
            uintptr_t services = 0;
            std::uint32_t handle = 0;
            std::uint8_t reloading = 0;
            if (settings.statusReloading && reload && read(p.pawn + kWeaponServices, services) && services &&
                read(services + kActiveWeapon, handle) && handle && handle != 0xffffffffu) {
                const auto weapon = resolve(entityList, handle);
                if (weapon && read(weapon + reload, reloading) && reloading == 1)
                    flags.push_back("RELOADING");
            }
            const float fontSize = 10.f * labelScale;
            for (std::size_t i = 0; i < flags.size(); ++i) {
                const float width = labelFont->CalcTextSizeA(fontSize, FLT_MAX, 0, flags[i]).x;
                esp_style::OutlinedLabel(draw, labelFont, fontSize, flags[i], b.x + 4.f * labelScale + width * .5f,
                                         a.y + i * (fontSize + 3.f * labelScale), settings.playerStatusColour,
                                         labelScale);
            }
        }
        std::string weaponText;
        if (settings.playerWeapon && entityList) {
            uintptr_t services = 0;
            std::uint32_t handle = 0;
            char weaponName[64]{};
            if (read(p.pawn + kWeaponServices, services) && services && read(services + kActiveWeapon, handle) &&
                handle != 0xffffffffu) {
                const uintptr_t active = resolve(entityList, handle);
                if (active && designerName(active, weaponName) && std::strncmp(weaponName, "weapon_", 7) == 0 &&
                    weaponName[7]) {
                    weaponText = UppercaseLabel(weaponName + 7);
                    std::replace(weaponText.begin(), weaponText.end(), '_', ' ');
                }
            }
        }

        bool hasKit = false;
        if (settings.defuseKit) {
            uintptr_t services = 0;
            std::uint8_t kit = 0;
            hasKit =
                read(p.pawn + kItemServices, services) && services && read(services + kHasDefuser, kit) && kit == 1;
        }

        char distanceText[32]{};
        const bool hasDistance = settings.distanceLabel && haveLocal;
        if (hasDistance)
            std::snprintf(distanceText, sizeof(distanceText), "%.0f m", distanceMetres);

        std::string ammoText;
        if (settings.ammoCount && attachedOffsets && entityList) {
            const auto clipOffset = attachedOffsets->OptionalField("C_BasePlayerWeapon::m_iClip1");
            uintptr_t services = 0;
            std::uint32_t handle = 0;
            int clip = -1;
            if (clipOffset && read(p.pawn + kWeaponServices, services) && services &&
                read(services + kActiveWeapon, handle) && handle && handle != 0xffffffffu) {
                const auto weapon = resolve(entityList, handle);
                if (weapon && read(weapon + clipOffset, clip) && clip >= 0 && clip <= 250)
                    ammoText = std::to_string(clip) + " AMMO";
            }
        }
        const int weaponMode = base_ui::GetWeaponLabelMode();
        const bool hasWeapon = !weaponText.empty() && weaponMode != 0;
        const bool hasAmmo = !ammoText.empty();
        const int segmentCount = int(hasWeapon) + int(hasDistance) + int(hasKit) + int(hasAmmo);
        if (segmentCount > 0) {
            const auto& layout = settings.layout[esp_layout::Details];
            const float detailScale = layout.scale * esp_style::DynamicLabelScale(layoutHeight);
            const float detailSize = esp_style::PlayerLabelSize * detailScale;
            const float padX = 9.f * detailScale;
            const float gap = 7.f * detailScale;
            const float separatorW = 1.f;
            const float stripHeight = std::max(detailSize, esp_style::WeaponIconSize * detailScale) + 4.f * detailScale;
            const char weaponGlyph = hasWeapon && weaponMode == 2 ? csgo_icons::Glyph(weaponText) : '\0';
            const bool fontIcon = weaponGlyph && csgo_icons::font && csgo_icons::font->IsGlyphInFont(weaponGlyph);
            const char iconText[2] = {weaponGlyph, '\0'};
            const float iconSize = esp_style::WeaponIconSize * detailScale;
            auto measureDetail = [&](const char* text) {
                return labelFont->CalcTextSizeA(detailSize, FLT_MAX, 0.f, text);
            };
            const float iconW = fontIcon ? csgo_icons::font->CalcTextSizeA(iconSize, FLT_MAX, 0.f, iconText).x
                                         : measureDetail(weaponText.c_str()).x;
            const float weaponW = hasWeapon ? (weaponMode == 2 ? iconW : measureDetail(weaponText.c_str()).x) : 0.f;
            const float distanceW = hasDistance ? measureDetail(distanceText).x : 0.f;
            const float kitW = hasKit ? measureDetail("KIT").x : 0.f;
            const float ammoW = hasAmmo ? measureDetail(ammoText.c_str()).x : 0.f;
            const float totalW =
                weaponW + distanceW + kitW + ammoW + (segmentCount - 1) * (2.f * gap + separatorW) + 2.f * padX;
            const float initialX = layoutCenterX + layout.x * layoutHeight - totalW * .5f;
            const float initialY = layoutBox.max.y + 5.f + layout.y * layoutHeight;
            const auto tag = esp_layout::PlaceLabel(layoutBox, bars, layout,
                                                    {{initialX, initialY}, {initialX + totalW, initialY + stripHeight}},
                                                    1.f, nameBounds ? &*nameBounds : nullptr);
            const auto stripMin = tag.min, stripMax = tag.max;
            const float leftX = stripMin.x, topY = stripMin.y;
            float segmentLeft = stripMin.x;
            float segmentX = leftX + padX;
            int remainingSegments = segmentCount;
            const auto fillSegment = [&](float width, ImU32 colour) {
                const float right = --remainingSegments ? segmentX + width + gap + separatorW * .5f : stripMax.x;
                esp_style::TagSegmentBackground(draw, stripMin, stripMax, segmentLeft, right, colour);
                segmentLeft = right;
                segmentX += width + 2.f * gap + separatorW;
            };
            if (hasWeapon)
                fillSegment(weaponW, settings.weaponBackground);
            if (hasAmmo)
                fillSegment(ammoW, settings.weaponBackground);
            if (hasDistance)
                fillSegment(distanceW, settings.distanceBackground);
            if (hasKit)
                fillSegment(kitW, settings.kitBackground);
            esp_style::BadgeEdges(draw, stripMin, stripMax, detailScale, settings.badgeAccent);

            float cursorX = leftX + padX;
            const float textY = topY + (stripHeight - detailSize) * 0.5f;
            auto separator = [&]() {
                cursorX += gap;
                draw->AddLine(ImVec2(cursorX, topY + 5.f), ImVec2(cursorX, topY + stripHeight - 5.f),
                              IM_COL32(245, 245, 245, 75), separatorW);
                cursorX += separatorW + gap;
            };
            auto textSegment = [&](const char* content, float width, ImU32 colour) {
                esp_style::OutlinedLabel(draw, labelFont, detailSize, content, cursorX + width * .5f, textY, colour,
                                         detailScale);
                cursorX += width;
            };
            bool previousSegment = false;
            if (hasWeapon) {
                if (weaponMode == 2 && fontIcon) {
                    ImFont* iconFont = csgo_icons::font;
                    const ImVec2 glyphSize = iconFont->CalcTextSizeA(iconSize, FLT_MAX, 0.f, iconText);
                    const ImVec2 iconPos(cursorX + (weaponW - glyphSize.x) * 0.5f,
                                         topY + (stripHeight - glyphSize.y) * 0.5f);
                    draw->AddText(iconFont, iconSize, ImVec2(iconPos.x + 1.f, iconPos.y + 1.f), IM_COL32(0, 0, 0, 255),
                                  iconText);
                    draw->AddText(iconFont, iconSize, iconPos, settings.playerWeaponColour, iconText);
                    cursorX += weaponW;
                } else {
                    textSegment(weaponText.c_str(), weaponW, settings.playerWeaponColour);
                }
                previousSegment = true;
            }
            if (hasAmmo) {
                if (previousSegment)
                    separator();
                textSegment(ammoText.c_str(), ammoW, settings.playerWeaponColour);
                previousSegment = true;
            }
            if (hasDistance) {
                if (previousSegment)
                    separator();
                textSegment(distanceText, distanceW, settings.distanceColour);
                previousSegment = true;
            }
            if (hasKit) {
                if (previousSegment)
                    separator();
                textSegment("KIT", kitW, settings.kitColour);
            }
        }
    }
    for (auto it = motion.begin(); it != motion.end();) {
        if (now - it->second.seen > 1000)
            it = motion.erase(it);
        else
            ++it;
    }
    // Update diagnostics string for the overlay window.
    if (status == "ESP: connected") {
        diagnostics = "Controllers: " + std::to_string(controllersFound) + "  Pawns: " + std::to_string(pawnsFound) +
                      "  Players: " + std::to_string(players.size()) + "  On screen: " + std::to_string(projected) +
                      "\nWorld: highest " + std::to_string(worldHighest) + ", weapon entities " +
                      std::to_string(worldNamedWeapons) + ", candidates " + std::to_string(weapons.size()) + ", tags " +
                      std::to_string(worldTags) + (worldSkip.empty() ? "" : " | last skipped: " + worldSkip);
    }
}

std::string Status() {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    return status;
}

std::string Diagnostics() {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    return diagnostics;
}

std::string TrajectoryStatus() {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    return trajectoryStatus;
}

std::string TintStatus() {
    // tintStatus is written by the worker under tintMutex, not stateMutex.
    std::lock_guard<std::recursive_mutex> tint(tintMutex);
    return tintStatus;
}
std::string RadarStatus() {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    return native_radar::Status();
}

float* PredictionMs() {
    return &predictionMs;
}

float FrameMs() {
    return frameMs;
}

float SampleMs() {
    return sampleMs;
}

void Shutdown() {
    player_stats::Shutdown();
    player_list::SetPageVisible(false);
    native_radar::Configure(false);
    {
        std::lock_guard<std::recursive_mutex> lock(stateMutex);
        tintWorkerStop = true;
    }
    tintWake.notify_one();
    if (tintWorker.joinable())
        tintWorker.join();
    // Do not unload our DLL while an async OBJ parse is still running.
    if (collisionLoading.valid())
        collisionLoading.wait();
    collisionLoading = {};
    ResetCollision();
    collisionMap.clear();
    {
        std::lock_guard<std::recursive_mutex> lock(stateMutex);
        aimGate.Reset();
        aimStatus = "Aimbot: stopped";
#ifdef _WIN32
        ReleaseTriggerInput();
#endif
        triggerGate.Reset();
        triggerLocalPawn = 0;
        triggerPaused = false;
        triggerStatus = "Triggerbot: stopped";
        disconnect();
        retryAt = 0;
        status = "Waiting for CS2";
    }
}
} // namespace esp_overlay
