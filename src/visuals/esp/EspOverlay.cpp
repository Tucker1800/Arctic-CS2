#include "src/menu/VisualEnhancements.hpp"
#include "src/menu/EspVisualStyle.hpp"
#include "src/visuals/esp/EspOverlay.hpp"
#include "src/aim/AimCore.hpp"
#include "src/memory/LocalMemory.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "src/game-state/GsiServer.hpp"
#include "src/menu/Base_Menu.h"
#include "imgui.h"
#include "src/resources/CsgoWeaponIcons.h"
#include "src/grenades/grenade_prediction.h"
#include "src/grenades/grenade_effects.h"
#include "src/grenades/grenade_trail.h"
#include "src/grenades/grenade_collision_mesh.h"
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

namespace base_ui {
    int GetWeaponLabelMode();
    int GetWorldLabelMode(int kind); // weapons=0, bomb=3
    bool GrenadePredictionEnabled();
    ImU32 GrenadePredictionColour();
}

namespace {
    // Fixed offsets are reserved for the original build.


    uintptr_t kBuildNumber = build_compatibility::buildNumberOffset;

    uintptr_t kEntityList = build_compatibility::fixedEntityListOffset;

    uintptr_t kLocalPawn = build_compatibility::localPawnOffset;

    uintptr_t kViewMatrix = 39252432;

    uintptr_t kViewAngles = 39321608;

    uintptr_t kHealth = 844, kTeam = 999, kScene = 816;

    uintptr_t kOrigin = 200, kDormant = 259;

    uintptr_t kPawnHandle = 2348, kPlayerName = 1788;

    constexpr uintptr_t kEntityStride = 112;

    uintptr_t kHighestEntityIndex = 8480, kIdentity = 16, kDesignerName = 32, kOwner = 1312;


    uintptr_t kRenderColour = 3232;
    // Optional collision data from the bundled schema; failed reads use type bounds.
    uintptr_t kCollision = 832, kBoundsMin = 64, kBoundsMax = 76, kRotation = 212;

    uintptr_t kWeaponServices = 4848, kActiveWeapon = 96, kItemServices = 4856, kHasDefuser = 72;
    std::shared_ptr<const runtime_offsets::Snapshot> attachedOffsets;
    void SelectOffsets(const std::shared_ptr<const runtime_offsets::Snapshot>& snapshot) {
        struct Binding { uintptr_t* target; uintptr_t fallback; const char* name; bool global; };
        static const Binding bindings[]{
            {&kBuildNumber, kBuildNumber, "dwBuildNumber", true},
            {&kEntityList, kEntityList, "dwEntityList", true},
            {&kLocalPawn, kLocalPawn, "dwLocalPlayerPawn", true},
            {&kViewMatrix, kViewMatrix, "dwViewMatrix", true},
            {&kViewAngles, kViewAngles, "dwViewAngles", true},
            {&kHighestEntityIndex, kHighestEntityIndex, "dwGameEntitySystem_highestEntityIndex", true},
            {&kHealth, kHealth, "C_BaseEntity::m_iHealth", false},
            {&kTeam, kTeam, "C_BaseEntity::m_iTeamNum", false},
            {&kScene, kScene, "C_BaseEntity::m_pGameSceneNode", false},
            {&kOrigin, kOrigin, "CGameSceneNode::m_vecAbsOrigin", false},
            {&kDormant, kDormant, "CGameSceneNode::m_bDormant", false},
            {&kPawnHandle, kPawnHandle, "CCSPlayerController::m_hPlayerPawn", false},
            {&kPlayerName, kPlayerName, "CBasePlayerController::m_iszPlayerName", false},
            {&kIdentity, kIdentity, "CEntityInstance::m_pEntity", false},
            {&kDesignerName, kDesignerName, "CEntityIdentity::m_designerName", false},
            {&kOwner, kOwner, "C_BaseEntity::m_hOwnerEntity", false},
            {&kRenderColour, kRenderColour, "C_BaseModelEntity::m_clrRender", false},
            {&kCollision, kCollision, "C_BaseEntity::m_pCollision", false},
            {&kBoundsMin, kBoundsMin, "CCollisionProperty::m_vecMins", false},
            {&kBoundsMax, kBoundsMax, "CCollisionProperty::m_vecMaxs", false},
            {&kRotation, kRotation, "CGameSceneNode::m_angAbsRotation", false},
            {&kWeaponServices, kWeaponServices, "C_BasePlayerPawn::m_pWeaponServices", false},
            {&kActiveWeapon, kActiveWeapon, "CPlayer_WeaponServices::m_hActiveWeapon", false},
            {&kItemServices, kItemServices, "C_BasePlayerPawn::m_pItemServices", false},
            {&kHasDefuser, kHasDefuser, "CCSPlayer_ItemServices::m_bHasDefuser", false},
        };
        for (const auto& binding : bindings)
            *binding.target = snapshot ? (binding.global ? snapshot->Global(binding.name) : snapshot->Field(binding.name)) : binding.fallback;
    }

    int NamedBone(uintptr_t pawn,uintptr_t lookupAddress,const char* name) {
#ifdef ARCTIC_MOCK_MEMORY
#ifdef ARCTIC_MOCK_BONE_LOOKUP
        return ARCTIC_MOCK_BONE_LOOKUP(pawn,lookupAddress,name);
#else
        return -1;
#endif
#else
        constexpr unsigned char expected[]={0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x89,0x30,0x03,0x00,0x00,0x48,0x8b,0xda,0x48,0x8b,0x01,0xff,0x50,0x68,0x48,0x8b};
        unsigned char actual[sizeof(expected)]{};
        SIZE_T bytes=0;
        if(!ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(lookupAddress),actual,sizeof(actual),&bytes) ||
           bytes!=sizeof(actual) || std::memcmp(actual,expected,sizeof(actual))) return -1;
        using Lookup=int(__fastcall*)(void*,const char*);
        __try {const int index=reinterpret_cast<Lookup>(lookupAddress)(reinterpret_cast<void*>(pawn),name);return index>=0 && index<256?index:-1;}
        __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {return -1;}
#endif
    }

    aim_core::Gate aimGate;
    uintptr_t aimLocalPawn=0;
    std::string aimStatus="Aimbot: disabled";
    bool aimPaused=false;
    aim_core::Gate triggerGate;
    std::string triggerStatus="Triggerbot: disabled";
    uintptr_t triggerLocalPawn=0;
    ULONGLONG triggerReleaseAt=0;
#ifdef _WIN32
    bool SendTriggerInput(DWORD flags) {
        INPUT input{};
        input.type=INPUT_MOUSE;
        input.mi.dwFlags=flags;
        return SendInput(1,&input,sizeof(input))==1;
    }
    bool ReleaseTriggerInput() {
        if(!triggerReleaseAt)return true;
        if(!SendTriggerInput(MOUSEEVENTF_LEFTUP))return false;
        triggerReleaseAt=0;
        return true;
    }
#endif
    struct Vec3 { float x, y, z; };

    struct Player { Vec3 pos; uintptr_t node, pawn, controller; std::uint32_t pawnHandle; int health; int team; char name[128]; };

    int worldHighest=0, worldNamedWeapons=0;
    struct WorldWeapon { uintptr_t entity, node; std::string name; int kind = 0; };

    HANDLE process = nullptr;
    HANDLE tintProcess = nullptr;

    DWORD attachedPid = 0;

    uintptr_t client = 0, engine = 0;

    uintptr_t localNode = 0;

    uintptr_t entityList = 0;

    ULONGLONG retryAt = 0, pollAt = 0;

    ULONGLONG worldPollAt = 0;

    int localTeam = 0;

    float matrix[16]{};

    std::vector<Player> players;

    std::vector<WorldWeapon> weapons;
    struct AreaVisual { arctic::grenades::LiveEffect effect; arctic::grenades::Vec3 center{}; float radius=0; std::array<float,72> groundZ{}; bool grounded=false; };
    std::map<int,uintptr_t> areaCandidates;
    std::map<uintptr_t,AreaVisual> liveAreas;
    std::map<uintptr_t,arctic::grenades::GrenadeTrail> grenadeTrails;
    std::string areaStatus="Live areas: disabled";
    int areaCursor=1,areaTick=-1;
    uintptr_t areaList=0;
    ULONGLONG areaPoll=0,areaFrame=0;
    void ClearAreas() {areaCandidates.clear();liveAreas.clear();grenadeTrails.clear();areaCursor=1;areaTick=-1;areaList=0;areaPoll=areaFrame=0;}

    std::string status = "Waiting for CS2";

    std::string diagnostics = "No game data yet";

    // Physics geometry is hash-bound to the installed map. Throw parameters,
    // spherical hull and effect footprints remain explicitly estimated.
    std::string trajectoryStatus = "Trajectory: disabled";
    Vec3 lastLocalSample{};
    Vec3 localThrowVelocity{};
    ULONGLONG lastLocalSampleAt = 0;
    // Render input smoothing is separate from the 50ms movement sampling.
    // Keeping this state between frames avoids visible trajectory jumps.
    struct TrajectoryFilter {
        bool ready = false;
        int kind = -1;
        ULONGLONG updatedAt = 0;
        Vec3 origin{}, inheritedVelocity{};
        float pitch = 0.0f, yaw = 0.0f;
    } trajectoryFilter;

    using CollisionMeshPtr = std::shared_ptr<const arctic::grenades::CollisionMesh>;
    struct MeshLoadResult { CollisionMeshPtr mesh; std::string error,map,stamp; unsigned generation=0; };
    CollisionMeshPtr collisionMesh;
    std::future<MeshLoadResult> collisionLoading;
    ULONGLONG collisionCheckAt = 0;
    std::string collisionError = "no map mesh", collisionMap, collisionStamp, collisionAttempt;
    unsigned collisionGeneration=0;
    arctic::grenades::Trajectory cachedGrenadeTrajectory;
    ULONGLONG lastTrajectorySimulation = 0;

    std::filesystem::path GetCollisionObjPath(const std::string& map) {
        wchar_t overridePath[32768]{};
        DWORD length=GetEnvironmentVariableW(L"ARCTIC_COLLISION_OBJ",overridePath,32768);
        if(length) return length<32768?std::filesystem::path(overridePath):std::filesystem::path{};
        MEMORY_BASIC_INFORMATION mem{};
        if(!VirtualQuery(reinterpret_cast<const void*>(&GetCollisionObjPath),&mem,sizeof(mem)))return {};
        wchar_t modulePath[32768]{};
        length=GetModuleFileNameW(reinterpret_cast<HMODULE>(mem.AllocationBase),modulePath,32768);
        if(!length || length>=32768)return {};
        return std::filesystem::path(modulePath).parent_path()/L"collision"/(map+".obj");
    }
    std::filesystem::path InstalledMapPath(const std::string& map) {
        wchar_t exe[32768]{};DWORD length=32768;
        if(!process || !QueryFullProcessImageNameW(process,0,exe,&length))return {};
        return std::filesystem::path(exe).parent_path().parent_path().parent_path()/L"csgo"/L"maps"/(map+".vpk");
    }
    void ResetCollision() {
        ++collisionGeneration;collisionMesh.reset();collisionStamp.clear();collisionAttempt.clear();collisionCheckAt=0;
        cachedGrenadeTrajectory={};lastTrajectorySimulation=0;trajectoryFilter={};
    }
    void CheckCollisionMesh(ULONGLONG now) {
        try {
        namespace gr=arctic::grenades;
        const auto state=Gsi().Snapshot();
        const bool fresh=state.received!=std::chrono::steady_clock::time_point{} &&
            std::chrono::steady_clock::now()-state.received<std::chrono::seconds(3);
        const std::string map=fresh && gr::SafeMapName(state.map)?state.map:"";
        if(map!=collisionMap) {ResetCollision();ClearAreas();collisionMap=map;}
        // Consume old jobs, but never install geometry from a previous map/session.
        if(collisionLoading.valid() && collisionLoading.wait_for(std::chrono::milliseconds(0))==std::future_status::ready) {
            try {
                const auto result=collisionLoading.get();
                if(result.generation==collisionGeneration && result.map==collisionMap && result.stamp==collisionStamp) {
                    collisionMesh=result.mesh;collisionError=result.error;lastTrajectorySimulation=0;
                }
            } catch(...) {collisionMesh.reset();collisionError="geometry load failed";lastTrajectorySimulation=0;}
        }
        if(map.empty()) {collisionError="fresh GSI map required ("+state.status+")";return;}
        if(now<collisionCheckAt)return;
        collisionCheckAt=now+1000;
        const auto path=GetCollisionObjPath(map),source=InstalledMapPath(map);
        if(!gr::LocalGeometryPath(path) || !gr::LocalGeometryPath(source)) {
            collisionMesh.reset();cachedGrenadeTrajectory={};lastTrajectorySimulation=0;
            collisionError="geometry requires absolute local paths / a registered module";return;
        }
        const auto stamp=path.u8string()+"|"+gr::CollisionFileStamp(path)+"|"+
            gr::CollisionFileStamp(std::filesystem::path(path.wstring()+L".json"))+"|"+
            gr::CollisionFileStamp(std::filesystem::path(path.wstring()+L".bvh"))+"|"+
            source.u8string()+"|"+gr::CollisionFileStamp(source);
        if(stamp!=collisionStamp) {
            collisionMesh.reset();collisionStamp=stamp;++collisionGeneration;
            cachedGrenadeTrajectory={};lastTrajectorySimulation=0;
        } else if(collisionMesh)return;
        if(collisionLoading.valid() || collisionAttempt==stamp)return;
        collisionAttempt=stamp;
        collisionError="loading/checking map physics ...";
        const unsigned generation=collisionGeneration;
        collisionLoading=std::async(std::launch::async,[path,source,map,stamp,generation]() -> MeshLoadResult {
            SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
            MeshLoadResult result;result.map=map;result.stamp=stamp;result.generation=generation;
            result.mesh=gr::LoadVerifiedMapObj(path,source,map,result.error);
            return result;
        });
        } catch(...) {
            ResetCollision();collisionCheckAt=now+5000;
            collisionError="geometry path/load request failed";
        }
    }

    int controllersFound = 0, pawnsFound = 0;

    struct Motion { Vec3 pos{}, velocity{}; ULONGLONG changed = 0, seen = 0; bool initialized = false; };

    std::unordered_map<uintptr_t, Motion> motion;

    struct PawnIdentity { uintptr_t controller; std::uint32_t handle; };


    struct TintBackup { PawnIdentity identity{}; std::uint32_t original = 0, applied = 0; bool written = false; };

    std::unordered_map<uintptr_t, TintBackup> tintBackups;


    std::string tintStatus = "Model tint: off";


    std::mutex stateMutex;

    std::condition_variable tintWake;

    std::thread tintWorker;

    bool tintWorkerStop = false;

    base_ui::LiveEspSettings tintSettings{};

    ULONGLONG tintRetryAt = 0;

    float predictionMs = 0.f, frameMs = 0.f, sampleMs = 0.f;

    ULONGLONG previousFrame = 0;

    void clearTint();

    void disconnect() {
        ClearAreas();
        clearTint();
        if (process) CloseHandle(process);
        process = nullptr;attachedPid = 0;client = engine = localNode = entityList = 0;players.clear();weapons.clear();worldPollAt = 0;localTeam = 0;
        controllersFound = pawnsFound = 0;diagnostics = "No game data yet";motion.clear();previousFrame = 0;sampleMs = 0.f;
        trajectoryStatus = "Trajectory: disconnected";
        lastLocalSampleAt = 0;
        localThrowVelocity = {};
        trajectoryFilter = {};
        cachedGrenadeTrajectory = {};
        lastTrajectorySimulation = 0;
    }

    template<class T> bool read(uintptr_t address, T& result) {
        SIZE_T count = 0;
        return address && process && ReadProcessMemory(process, reinterpret_cast<LPCVOID>(address),
            &result, sizeof(T), &count) && count == sizeof(T);
    }

    uintptr_t module(DWORD pid, const wchar_t* name) {
        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
        if (snapshot == INVALID_HANDLE_VALUE) return 0;
        MODULEENTRY32W entry{};entry.dwSize = sizeof(entry);uintptr_t result = 0;
        if (Module32FirstW(snapshot, &entry)) do {
            if (_wcsicmp(entry.szModule, name) == 0) {
                result = reinterpret_cast<uintptr_t>(entry.modBaseAddr);break;
            }
        } while (Module32NextW(snapshot, &entry));
        CloseHandle(snapshot);return result;
    }

    bool attach(HWND game, ULONGLONG now) {
        DWORD pid = 0;
        if (!game || !IsWindow(game) || !GetWindowThreadProcessId(game, &pid)) {
            disconnect(); status = "Waiting for CS2";return false;
        }
        if (attachedPid && (pid != attachedPid || (process && WaitForSingleObject(process, 0) != WAIT_TIMEOUT))) {
            disconnect();retryAt = 0;
        }
        auto snapshot = runtime_offsets::Current();
        if (snapshot && (!snapshot->espReady || !build_compatibility::SupportsRuntimeLayout(snapshot->build) || pid != GetCurrentProcessId() ||
            snapshot->client != reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll")) ||
            snapshot->engine != reinterpret_cast<uintptr_t>(GetModuleHandleW(L"engine2.dll")) ||
            snapshot->schema != reinterpret_cast<uintptr_t>(GetModuleHandleW(L"schemasystem.dll")))) snapshot.reset();
        if (process && snapshot != attachedOffsets) { disconnect(); retryAt = 0; }
        if (process) return true;
        if (now < retryAt) return false;
        retryAt = now + 3000;

        process = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid);
        if (!process) { status = "ESP: process access denied";return false; }
        attachedPid = pid;
        SelectOffsets(snapshot);
        attachedOffsets = snapshot;
        client = module(pid, L"client.dll");engine = module(pid, L"engine2.dll");
        int build = 0;
        if (!client || !engine || !read(engine + kBuildNumber, build)) {
            disconnect();status = "ESP: game modules unavailable";return false;
        }
        if (build != build_compatibility::fixedLayoutBuild && !(build == build_compatibility::schemaLayoutBuild && snapshot && snapshot->build == build)) {
            disconnect();status = "ESP: detected build " + std::to_string(build) + " is unsupported";return false;
        }
        status = "ESP: connected";pollAt = 0;return true;
    }

    uintptr_t resolve(uintptr_t list, unsigned index) {
        index &= 0x7fff;
        uintptr_t chunk = 0, entity = 0;
        if (!index || !read(list + 16 + 8 * (index >> 9), chunk) || !chunk) return 0;
        if (!read(chunk + kEntityStride * (index & 511), entity)) return 0;
        return entity;
    }

    bool designerName(uintptr_t entity, char(&name)[64]) {
        uintptr_t identity = 0, address = 0; SIZE_T count = 0;
        if (!read(entity + kIdentity, identity) || !identity || !read(identity + kDesignerName, address) || !address ||
            !ReadProcessMemory(process, reinterpret_cast<LPCVOID>(address), name, sizeof(name) - 1, &count) || !count) return false;
        name[sizeof(name) - 1] = 0; return true;
    }

    // Uses the same validated active-weapon handle / designer-name access that
    // the existing player-weapon ESP uses. Unknown weapons never draw an arc.
    std::optional<arctic::grenades::GrenadeKind> equippedGrenade() {
        using namespace arctic::grenades;
        if (!entityList) return std::nullopt;
        uintptr_t pawn = 0, services = 0;
        std::uint32_t handle = 0;
        if (!read(client + kLocalPawn, pawn) || !pawn ||
            !read(pawn + kWeaponServices, services) || !services ||
            !read(services + kActiveWeapon, handle) || !handle || handle == 0xffffffffu)
            return std::nullopt;
        const uintptr_t weapon = resolve(entityList, handle);
        char name[64]{};
        if (!weapon || !designerName(weapon, name)) return std::nullopt;
        if (std::strcmp(name, "weapon_hegrenade") == 0) return GrenadeKind::HE;
        if (std::strcmp(name, "weapon_flashbang") == 0) return GrenadeKind::Flashbang;
        if (std::strcmp(name, "weapon_smokegrenade") == 0) return GrenadeKind::Smoke;
        if (std::strcmp(name, "weapon_molotov") == 0) return GrenadeKind::Molotov;
        if (std::strcmp(name, "weapon_decoy") == 0) return GrenadeKind::Decoy;
        if (std::strcmp(name, "weapon_incgrenade") == 0) return GrenadeKind::Incendiary;
        return std::nullopt;
    }

    const char* grenadeLabel(arctic::grenades::GrenadeKind kind) {
        using G = arctic::grenades::GrenadeKind;
        switch (kind) {
        case G::HE: return "HE";
        case G::Flashbang: return "Flash";
        case G::Smoke: return "Smoke";
        case G::Molotov: return "Molotov";
        case G::Decoy: return "Decoy";
        case G::Incendiary: return "Incendiary";
        }
        return "Unknown";
    }

    std::string UppercaseLabel(std::string label) {
        for (char& c : label) {
            if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        }
        return label;
    }

    bool IsUnownedWeapon(uintptr_t entity, uintptr_t list) {
        std::uint32_t owner = 0;
        if (!read(entity + kOwner, owner)) return false;
        if (!owner || owner == 0xffffffffu) return true;
        if (!attachedOffsets || attachedOffsets->build != build_compatibility::schemaLayoutBuild) return false;
        const auto offset = attachedOffsets->Field("CPlayer_WeaponServices::m_hMyWeapons");
        const auto pawn = resolve(list, owner);
        uintptr_t services = 0, memory = 0;
        int count = 0, capacity = 0;
        if (!offset || !pawn || !read(pawn + kWeaponServices, services) || !services) return false;
        const auto inventory = services + offset;
        if (!read(inventory, count) || !read(inventory + 8, memory) ||
            !read(inventory + 16, capacity) || count < 0 || count > 64 ||
            capacity < count || capacity > 1024 || (count && !memory)) return false;
        for (int i = 0; i < count; ++i) {
            std::uint32_t handle = 0;
            if (!read(memory + sizeof(handle) * i, handle)) return false;
            if (handle && handle != 0xffffffffu) {
                const auto carried = resolve(list, handle);
                if (!carried || carried == entity) return false;
            }
        }
        return true;
    }

    void updateWeapons() {
        worldHighest=worldNamedWeapons=0;
        uintptr_t list = 0;
        int highest = 0;
        std::vector<WorldWeapon> next;
        if (!read(client + kEntityList, list) || !list || !read(list + kHighestEntityIndex, highest) || highest < 1 || highest>32767) {
            weapons.clear(); return;
        }
        worldHighest=highest;
        for (int i = 1;i <= std::max(highest, 1024);++i) {
            const uintptr_t entity = resolve(list, static_cast<unsigned>(i));
            uintptr_t node = 0; char name[64]{};
            if (!entity || !designerName(entity, name)) continue;
            const bool isWeapon = std::strncmp(name, "weapon_", 7) == 0 && name[7];
            const bool hostage = std::strcmp(name, "hostage_entity") == 0 || std::strcmp(name, "hostage") == 0;
            if (!isWeapon && !hostage) continue;
            if (isWeapon) ++worldNamedWeapons;
            if (!read(entity + kScene, node) || !node) continue;
            if (isWeapon && !IsUnownedWeapon(entity, list)) continue;
            const int kind = hostage ? 2 : std::strcmp(name, "weapon_c4") == 0 ? 3 : 0;
            next.push_back({ entity,node,hostage ? "Hostage" : kind == 3 ? "Bomb" : name + 7,kind });
        }
        weapons = std::move(next);
    }

    void update() {
        uintptr_t list = 0, local = 0;
        float view[16]{};
        std::vector<Player> next;
        controllersFound = pawnsFound = 0;
        int localHealth = 0;
        std::uint8_t team = 0;
        if (!read(client + kEntityList, list) || !list || !read(client + kLocalPawn, local) || !local ||
            !read(client + kViewMatrix, view) || !read(local + kTeam, team) ||
            !read(local + kHealth, localHealth) || (team != 2 && team != 3) ||
            localHealth < 0 || localHealth>100) {
            clearTint();players.clear();localNode = entityList = 0;status = "ESP: waiting for game state";diagnostics = "No valid game data";return;
        }
        for (float v : view) if (!std::isfinite(v)) { clearTint();players.clear();status = "ESP: invalid view matrix";diagnostics = "No valid game data";return; }

        if (attachedOffsets && attachedOffsets->build == build_compatibility::schemaLayoutBuild) {
            bool localPawnResolved = false;
            for (unsigned i = 1; i <= 64; ++i) {
                const uintptr_t controller = resolve(list, i);
                std::uint32_t handle = 0;
                if (controller && read(controller + kPawnHandle, handle) &&
                    handle != 0xffffffffu && resolve(list, handle) == local) {
                    localPawnResolved = true;
                    break;
                }
            }
            if (!localPawnResolved) {
                clearTint();
                players.clear();
                localNode = entityList = 0;
                status = "ESP: schema entity layout check pending";
                diagnostics = "No controller handle resolved to the local pawn";
                return;
            }
        }

        for (unsigned i = 1;i <= 64;++i) {
            uintptr_t controller = resolve(list, i), pawn = 0, node = 0;
            std::uint32_t handle = 0;
            if (!controller) continue;
            ++controllersFound;
            if (!read(controller + kPawnHandle, handle) || handle == 0xffffffffu) continue;
            pawn = resolve(list, handle);
            if (!pawn || pawn == local) continue;
            ++pawnsFound;
            if (!read(pawn + kScene, node) || !node)continue;
            std::uint8_t dormant = 0, playerTeam = 0;
            Player p{};
            if (!read(node + kDormant, dormant) || dormant || !read(node + kOrigin, p.pos) ||
                !read(pawn + kHealth, p.health) || !read(pawn + kTeam, playerTeam)) continue;
            if (p.health <= 0 || p.health > 100 || (playerTeam != 2 && playerTeam != 3) ||
                !std::isfinite(p.pos.x) || !std::isfinite(p.pos.y) || !std::isfinite(p.pos.z)) continue;
            p.team = playerTeam; p.node = node; p.pawn = pawn; p.controller = controller; p.pawnHandle = handle;
            SIZE_T readBytes = 0;
            if (!ReadProcessMemory(process, reinterpret_cast<LPCVOID>(controller + kPlayerName),
                p.name, sizeof(p.name) - 1, &readBytes) || !readBytes) {
                strncpy_s(p.name, sizeof(p.name), "Player", _TRUNCATE);
            }
            p.name[sizeof(p.name) - 1] = 0;
            next.push_back(p);
        }
        uintptr_t node = 0;
        localNode = read(local + kScene, node) ? node : 0; entityList = list;
        std::copy(view, view + 16, matrix);localTeam = team;players = std::move(next);status = "ESP: connected";
    }

    bool ReadAimPunch(const runtime_offsets::Snapshot& offsets,uintptr_t pawn,aim_core::Angles& punch) {
        const auto field=[&](const char* name) {
            const auto it=offsets.fields.find(name);
            return it==offsets.fields.end()?uintptr_t(0):it->second;
        };
        const auto shotsOffset=field("C_CSPlayerPawn::m_iShotsFired");
        const auto servicesOffset=field("C_CSPlayerPawn::m_pAimPunchServices");
        const auto punchOffset=field("CCSPlayer_AimPunchServices::m_predictableBaseAngle");
        int shots=0;
        if(!shotsOffset || !servicesOffset || !punchOffset || !read(pawn+shotsOffset,shots))return false;
        if(shots<=0){punch={};return true;}
        uintptr_t services=0;
        return read(pawn+servicesOffset,services) && services && read(services+punchOffset,punch) &&
            std::abs(punch.pitch)<=45.f && std::abs(punch.yaw)<=45.f;
    }

    bool project(const Vec3& v, const ImVec2& size, ImVec2& out) {
        float w = matrix[12] * v.x + matrix[13] * v.y + matrix[14] * v.z + matrix[15];
        if (w < 0.01f || !std::isfinite(w))return false;
        float x = (matrix[0] * v.x + matrix[1] * v.y + matrix[2] * v.z + matrix[3]) / w;
        float y = (matrix[4] * v.x + matrix[5] * v.y + matrix[6] * v.z + matrix[7]) / w;
        if (!std::isfinite(x) || !std::isfinite(y) || std::abs(x) > 4 || std::abs(y) > 4)return false;
        out = ImVec2((x + 1) * size.x * .5f, (1 - y) * size.y * .5f);return true;
    }
    void GrenadeGlow(ImDrawList* draw,ImVec2 a,ImVec2 b,ImU32 colour) {
        const ImU32 rgb=colour & ~IM_COL32_A_MASK;
        const unsigned alpha=(colour>>IM_COL32_A_SHIFT)&255;
        draw->AddLine(a,b,rgb|((alpha/12)<<IM_COL32_A_SHIFT),12.f);
        draw->AddLine(a,b,rgb|((alpha/6)<<IM_COL32_A_SHIFT),8.f);
        draw->AddLine(a,b,rgb|((alpha/3)<<IM_COL32_A_SHIFT),5.f);
        draw->AddLine(a,b,colour,2.2f);
    }
    bool TrailProjectile(const char* name) {
        return !strcmp(name,"smokegrenade_projectile") || !strcmp(name,"flashbang_projectile") || !strcmp(name,"molotov_projectile");
    }

    void DrawLiveAreas(ImDrawList* draw,ImVec2 size,ULONGLONG now,Vec3 local,bool haveLocal,bool teamCheck) {
        namespace gr=arctic::grenades;
        if(!base_ui::GrenadePredictionEnabled() || !attachedOffsets) {ClearAreas();areaStatus="Live areas: enable Grenade prediction / waiting for offsets";return;}
        uintptr_t list=0;int highest=0,tick=-1;
        if(!read(client+kEntityList,list) || !list || !read(list+kHighestEntityIndex,highest) || highest<1 || highest>32767) {ClearAreas();areaStatus="Live areas: entity list unavailable";return;}
        const auto& globals=attachedOffsets->globals;
        auto clock=globals.find("dwNetworkGameClient"),ticks=globals.find("dwNetworkGameClient_clientTickCount");
        uintptr_t network=0;
        if(clock!=globals.end() && ticks!=globals.end() && read(engine+clock->second,network) && network)
            read(network+ticks->second,tick);
        if(list!=areaList || (tick>=0 && areaTick>=0 && tick<areaTick))ClearAreas();
        areaList=list;areaTick=tick;
        const auto started=std::chrono::steady_clock::now();
        for(int n=0;n<128;++n) {
            if(areaCursor>highest)areaCursor=1;
            const int index=areaCursor++;const auto entity=resolve(list,index);char name[64]{};
            if(entity && designerName(entity,name) && (!strcmp(name,"inferno") || TrailProjectile(name))) {
                if(areaCandidates.size()<64 || areaCandidates.count(index))areaCandidates[index]=entity;
            } else areaCandidates.erase(index);
            if(std::chrono::steady_clock::now()-started>std::chrono::microseconds(600))break;
        }
        // Sample already discovered projectiles at render cadence (capped at ~66Hz).
        // No engine console commands, server flags or predicted samples are used.
        for(const auto& candidate:areaCandidates) {
            const auto entity=candidate.second;char name[64]{};uintptr_t node=0;Vec3 position{};
            if(resolve(list,candidate.first)!=entity || !designerName(entity,name) || !TrailProjectile(name) ||
                !read(entity+kScene,node) || !node || !read(node+kOrigin,position))continue;
            if(grenadeTrails.size()<24 || grenadeTrails.count(entity))
                grenadeTrails[entity].Observe({position.x,position.y,position.z},now);
        }
        if(now>=areaPoll) {
            areaPoll=now+100;
            std::map<uintptr_t,AreaVisual> next;
            int fireEntities=0;std::string fireRejected, smokeRejected;
            for(auto it=areaCandidates.begin();it!=areaCandidates.end();) {
                char name[64]{};const auto entity=it->second;
                if(resolve(list,it->first)!=entity || !designerName(entity,name) || (strcmp(name,"inferno") && !TrailProjectile(name))) {it=areaCandidates.erase(it);continue;}
                // Flash/molotov projectile layouts must never be decoded as smoke.
                if(strcmp(name,"inferno") && strcmp(name,"smokegrenade_projectile")) {++it;continue;}
                const bool isFire=!strcmp(name,"inferno");if(isFire)++fireEntities;
                const char* reason=nullptr;
                auto effect=gr::ReadLiveEffect(entity,!strcmp(name,"inferno")?gr::EffectKind::Fire:gr::EffectKind::Smoke,attachedOffsets->fields,
                    [&](uintptr_t address,void* out,size_t bytes){SIZE_T got=0;return ReadProcessMemory(process,reinterpret_cast<LPCVOID>(address),out,bytes,&got) && got==bytes;},&reason);
                if(!effect && reason) (isFire ? fireRejected : smokeRejected)=reason;
                if(effect) {
                    AreaVisual visual{*effect,effect->center,effect->radius};auto old=liveAreas.find(entity);
                    if(old!=liveAreas.end() && old->second.effect.beginTick==effect->beginTick && old->second.effect.kind==effect->kind && (old->second.center-effect->center).length_sq()<256*256) {
                        visual.center=old->second.center;visual.radius=old->second.radius;
                    }
                    // Cache terrain samples with the effect update, never run 72
                    // extra geometry queries per effect per rendering frame.
                    visual.groundZ.fill(effect->center.z);
                    if(collisionMesh && next.size()<16) {
                        visual.grounded=true;
                        float anchor=effect->center.z;
                        const auto floor=collisionMesh->TraceSphere(effect->center+gr::Vec3{0,0,8},effect->center-gr::Vec3{0,0,384},.5f);
                        const bool haveFloor=floor && floor->hit && floor->normal.z>.5f;
                        if(haveFloor)anchor=floor->end_pos.z;
                        for(int n=0;n<72;++n) {
                            const float angle=n*6.2831853f/72;
                            const float x=effect->center.x+effect->radius*std::cos(angle),y=effect->center.y+effect->radius*std::sin(angle);
                            const auto hit=collisionMesh->TraceSphere({x,y,anchor+12},{x,y,anchor-128},0.5f);
                            if(hit && hit->hit && hit->normal.z>.5f)visual.groundZ[n]=hit->end_pos.z;
                            // Keep a continuous reference footprint where a wall
                            // interrupts the terrain query. This plane is approximate.
                            else {visual.groundZ[n]=anchor;visual.grounded=false;}
                        }
                    }
                    next.emplace(entity,std::move(visual));
                }
                ++it;
            }
            liveAreas=std::move(next);
            const auto& f=attachedOffsets->fields;
            const bool smokeReady=f.count("C_SmokeGrenadeProjectile::m_bDidSmokeEffect") && f.count("C_SmokeGrenadeProjectile::m_vSmokeDetonationPos");
            const bool fireReady=f.count("C_Inferno::m_fireCount") && f.count("C_Inferno::m_firePositions") && f.count("C_Inferno::m_bFireIsBurning");
            areaStatus="Live areas v5: smoke "+std::string(smokeReady?"ready":"schema missing")+", fire "+(fireReady?"ready":"schema missing")+
                " | tracked "+std::to_string(areaCandidates.size())+", active "+std::to_string(liveAreas.size())+", trails "+std::to_string(grenadeTrails.size())+
                " | fire entities "+std::to_string(fireEntities)+(fireRejected.empty()?"":" | fire: "+fireRejected)+(smokeRejected.empty()?"":" | smoke: "+smokeRejected);
        }
        const float blend=areaFrame?1-std::exp(-float(std::min<ULONGLONG>(now-areaFrame,100))/80.f):1;areaFrame=now;
        auto badge=[&](ImVec2 p,const char* title,const char* detail,ImU32 colour,float fraction) {
            const ImVec2 a=ImGui::CalcTextSize(title),b=ImGui::CalcTextSize(detail);
            const float w=std::max(a.x,b.x)+26,h=a.y+b.y+22;
            p.x=std::clamp(p.x-w*.5f,4.f,std::max(4.f,size.x-w-4));p.y=std::clamp(p.y,4.f,std::max(4.f,size.y-h-4));
            draw->AddRectFilled(ImVec2(p.x-2,p.y-2),ImVec2(p.x+w+2,p.y+h+2),IM_COL32(0,0,0,65),9);
            draw->AddRectFilled(p,ImVec2(p.x+w,p.y+h),IM_COL32(10,16,24,225),8);
            draw->AddRect(p,ImVec2(p.x+w,p.y+h),colour,8.f,ImDrawFlags_None,1.f);
            draw->AddCircleFilled(ImVec2(p.x+8,p.y+12),2.5f,colour);
            draw->AddText(ImVec2(p.x+15,p.y+5),IM_COL32(245,249,255,255),title);
            draw->AddText(ImVec2(p.x+12,p.y+8+a.y),IM_COL32(179,192,207,255),detail);
            draw->AddRectFilled(ImVec2(p.x+8,p.y+h-5),ImVec2(p.x+w-8,p.y+h-3),IM_COL32(65,76,90,180),2);
            if(fraction>0)draw->AddRectFilled(ImVec2(p.x+8,p.y+h-5),ImVec2(p.x+8+(w-16)*fraction,p.y+h-3),colour,2);
        };
        draw->PushClipRect(ImVec2(0,0),size,true);
        for(auto it=grenadeTrails.begin();it!=grenadeTrails.end();) {
            const float opacity=it->second.Opacity(now);
            if(opacity<=0) {it=grenadeTrails.erase(it);continue;}
            const ImU32 selected=base_ui::GrenadePredictionColour();
            const ImU32 colour=(selected & ~IM_COL32_A_MASK) | (unsigned(float((selected>>IM_COL32_A_SHIFT)&255)*opacity)<<IM_COL32_A_SHIFT);
            ImVec2 previous{};bool valid=false;
            for(const auto& p:it->second.points) {
                ImVec2 screen{};const bool projected=project({p.x,p.y,p.z},size,screen);
                if(projected && valid)GrenadeGlow(draw,previous,screen,colour);
                valid=projected;previous=screen;
            }
            ++it;
        }
        for(auto& entry:liveAreas) {
            auto& v=entry.second;const auto& e=v.effect;v.center=v.center+(e.center-v.center)*blend;v.radius+=(e.radius-v.radius)*blend;
            const bool fire=e.kind==gr::EffectKind::Fire;const auto timer=gr::RemainingEffect(e,tick);
            const ImU32 rgb=base_ui::GrenadePredictionColour() & ~IM_COL32_A_MASK;
            const ImU32 colour=rgb | (230u<<IM_COL32_A_SHIFT);
            for(int i=0;i<72;++i) {
                const float a=i*6.2831853f/72,b=(i+1)*6.2831853f/72;ImVec2 p,q;
                const float z0=v.groundZ[i],z1=v.groundZ[(i+1)%72];
                if(!std::isfinite(z0) || !std::isfinite(z1))continue;
                if(project({v.center.x+v.radius*std::cos(a),v.center.y+v.radius*std::sin(a),z0+3},size,p) &&
                   project({v.center.x+v.radius*std::cos(b),v.center.y+v.radius*std::sin(b),z1+3},size,q)) {
                    GrenadeGlow(draw,p,q,colour);
                }
            }
            ImVec2 screen;
            if(project({v.center.x,v.center.y,v.center.z+24},size,screen)) {
                char title[96];
                if(timer.known && timer.remaining>0)snprintf(title,sizeof(title),"%s  ~%.1fs",fire?"FIRE":"SMOKE",timer.remaining);
                else snprintf(title,sizeof(title),"%s  %s",fire?"FIRE":"SMOKE",timer.known?"FADING":"TIME UNKNOWN");
                badge(screen,title,fire?"If exposed: ~40 HP/s | approx. area":"Smoke: 0 HP | approx. area / fade",colour,timer.known?timer.fraction:1);
            }
        }
        auto damageLabel=[&](Vec3 feet,int hp,ImVec2 anchor,const char* name) {
            for(const auto& entry:liveAreas) {
                const auto& e=entry.second.effect;if(e.kind!=gr::EffectKind::Fire)continue;
                auto damage=gr::EstimateEffectDamage(e,tick,{feet.x,feet.y,feet.z},hp,gr::EffectSight::Clear);
                if(!damage.inFire)continue;
                // Conditional exposure model: static/dynamic occlusion and server damage rules are not measured.
                char title[96],detail[128];snprintf(title,sizeof(title),"%.40s | IF EXPOSED (EST.)",name);
                if(damage.totalKnown)snprintf(detail,sizeof(detail),"~%.0f HP next 1s / ~%.0f if staying",damage.nextSecond,damage.ifStaying);
                else snprintf(detail,sizeof(detail),"~%.0f HP next 1s if exposed",damage.nextSecond);
                badge(anchor,title,detail,IM_COL32(255,141,70,230),1);return true; // do not sum overlapping fires
            }
            return false;
        };
        if(haveLocal) {uintptr_t pawn=0;int hp=0;if(read(client+kLocalPawn,pawn) && pawn && read(pawn+kHealth,hp))damageLabel(local,hp,ImVec2(size.x*.5f,size.y-130),"YOU");}
        int shown=0;
        std::vector<const Player*> nearby;
        for(const auto& p:players)nearby.push_back(&p);
        auto distance=[&](const Player* p){const float x=p->pos.x-local.x,y=p->pos.y-local.y;return x*x+y*y;};
        std::sort(nearby.begin(),nearby.end(),[&](const Player* a,const Player* b){return distance(a)<distance(b);});
        for(const auto* player:nearby) {
            const auto& p=*player;
            if(shown>=12)break;
            if(teamCheck && p.team==localTeam)continue;
            const float dx=p.pos.x-local.x,dy=p.pos.y-local.y;
            if(!haveLocal || dx*dx+dy*dy>2000.f*2000.f)continue;
            ImVec2 screen;if(project({p.pos.x,p.pos.y,p.pos.z+44},size,screen) && damageLabel(p.pos,p.health,screen,p.name))++shown;
        }
        draw->PopClipRect();
    }

    bool projectWorldBounds(const WorldWeapon& entity, const Vec3& origin, const ImVec2& size, ImVec2& min, ImVec2& max) {
        Vec3 low{},high{};
        switch(entity.kind) {
        case 0: low={-24,-6,-3};high={24,6,8};break;
        case 3: low={-10,-8,0};high={10,8,8};break;
        default:return false;
        }
        uintptr_t collision=0;Vec3 actualLow{},actualHigh{};
        auto validAxis=[](float a,float b){return std::isfinite(a) && std::isfinite(b) &&
            std::fabs(a)<=512 && std::fabs(b)<=512 && b-a>.01f && b-a<512;};
        if(read(entity.entity+kCollision,collision) && collision && read(collision+kBoundsMin,actualLow) &&
            read(collision+kBoundsMax,actualHigh) && validAxis(actualLow.x,actualHigh.x) &&
            validAxis(actualLow.y,actualHigh.y) && validAxis(actualLow.z,actualHigh.z)) {
            low=actualLow;high=actualHigh;
        }
        Vec3 angles{};
        if(!read(entity.node+kRotation,angles) || !std::isfinite(angles.x) || !std::isfinite(angles.y) ||
            !std::isfinite(angles.z) || std::fabs(angles.x)>3600 || std::fabs(angles.y)>3600 || std::fabs(angles.z)>3600)angles={};
        constexpr float radians=3.14159265f/180.f;
        const float cp=std::cos(angles.x*radians),sp=std::sin(angles.x*radians);
        const float cy=std::cos(angles.y*radians),sy=std::sin(angles.y*radians);
        const float cr=std::cos(angles.z*radians),sr=std::sin(angles.z*radians);
        min=ImVec2(FLT_MAX,FLT_MAX);max=ImVec2(-FLT_MAX,-FLT_MAX);
        for(int i=0;i<8;++i) {
            const Vec3 local{(i&1)?high.x:low.x,(i&2)?high.y:low.y,(i&4)?high.z:low.z};
            const Vec3 world{
                origin.x+cy*cp*local.x+(cy*sp*sr-sy*cr)*local.y+(cy*sp*cr+sy*sr)*local.z,
                origin.y+sy*cp*local.x+(sy*sp*sr+cy*cr)*local.y+(sy*sp*cr-cy*sr)*local.z,
                origin.z-sp*local.x+cp*sr*local.y+cp*cr*local.z};
            ImVec2 screen;
            if(!project(world,size,screen))return false;
            min.x=std::min(min.x,screen.x);min.y=std::min(min.y,screen.y);
            max.x=std::max(max.x,screen.x);max.y=std::max(max.y,screen.y);
        }
        return std::isfinite(min.x) && std::isfinite(min.y) && std::isfinite(max.x) && std::isfinite(max.y) &&
            max.x-min.x>1 && max.y-min.y>1 && max.x-min.x<size.x*2 && max.y-min.y<size.y*2 &&
            max.x>=0 && max.y>=0 && min.x<=size.x && min.y<=size.y;
    }

    template<class T> bool writeTint(uintptr_t address, const T& value) {
        SIZE_T count = 0;
        return tintProcess && WriteProcessMemory(tintProcess, reinterpret_cast<LPVOID>(address), &value, sizeof(value), &count) && count == sizeof(value);
    }

    bool samePawn(uintptr_t pawn, const PawnIdentity& backup) {
        std::uint32_t handle = 0;
        return entityList && read(backup.controller + kPawnHandle, handle) && handle == backup.handle && resolve(entityList, handle) == pawn;
    }

    void clearTint() {
        for (const auto& item : tintBackups) {
            std::uint32_t current = 0;
            if (item.second.written && samePawn(item.first, item.second.identity) &&
                read(item.first + kRenderColour, current) && current == item.second.applied)
                writeTint(item.first + kRenderColour, item.second.original);
        }
        tintBackups.clear(); tintStatus = "Model tint: off";
        if (tintProcess) CloseHandle(tintProcess);
        tintProcess = nullptr; tintRetryAt = 0;
    }
    void updateTint(const base_ui::LiveEspSettings& settings) {
        if (!settings.experimentalTint) { if (tintProcess || !tintBackups.empty()) clearTint(); return; }

        if (!tintProcess) {
            const ULONGLONG now = GetTickCount64();
            if (now < tintRetryAt) return;
            tintRetryAt = now + 3000;
            tintProcess = OpenProcess(PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, attachedPid);
            if (!tintProcess) { tintStatus = "Model tint: write access denied";return; }
        }

        for (auto it = tintBackups.begin();it != tintBackups.end();) {
            const auto found = std::find_if(players.begin(), players.end(), [&](const Player& p) {
                return p.pawn == it->first && p.controller == it->second.identity.controller && p.pawnHandle == it->second.identity.handle &&
                    (!settings.teamCheck || p.team != localTeam);
                });
            if (!settings.experimentalTint || found == players.end() || !samePawn(it->first, it->second.identity)) {
                std::uint32_t current = 0;
                if (it->second.written && samePawn(it->first, it->second.identity) && read(it->first + kRenderColour, current) && current == it->second.applied)
                    writeTint(it->first + kRenderColour, it->second.original);
                it = tintBackups.erase(it);
            }
            else ++it;
        }

        bool tintFailed = false;
        if (settings.experimentalTint) for (const Player& p : players) {
            if (settings.teamCheck && p.team == localTeam) continue;
            auto it = tintBackups.find(p.pawn);
            if (it == tintBackups.end()) {
                TintBackup backup{};backup.identity.controller = p.controller;backup.identity.handle = p.pawnHandle;
                if (!samePawn(p.pawn, backup.identity) || !read(p.pawn + kRenderColour, backup.original)) { tintFailed = true;continue; }
                it = tintBackups.emplace(p.pawn, backup).first;
            }
            auto& backup = it->second; std::uint32_t current = 0;
            if (!samePawn(p.pawn, backup.identity) || !read(p.pawn + kRenderColour, current)) { tintFailed = true;continue; }
            if (current != settings.tintColour) {
                if (writeTint(p.pawn + kRenderColour, settings.tintColour)) { backup.applied = settings.tintColour;backup.written = true; }
                else tintFailed = true;
            }
        }
        tintStatus = !settings.experimentalTint ? "Model tint: off" : tintFailed ? "Model tint: some reads or writes failed" :
            tintBackups.empty() ? "Model tint: ready, no players" : "Model tint: experimental writes active";
    }

    void runTintWorker() {
        std::unique_lock<std::mutex> lock(stateMutex);
        while (!tintWorkerStop) {
            if ((tintSettings.experimentalTint) && process) updateTint(tintSettings);
            tintWake.wait_for(lock, std::chrono::milliseconds((tintSettings.experimentalTint) ? 2 : 100), [] {return tintWorkerStop;});
        }
    }
}

namespace esp_overlay {
    const char* AimStatus() {
        static std::string display;
        display=aimPaused?"Paused | "+aimStatus:aimStatus;
        return display.c_str();
    }

    void UpdateAim(HWND game,bool inputBlocked) {
        const auto settings=base_ui::GetLiveAimSettings();
        aimPaused=settings.enabled && inputBlocked;
        const bool validKey=settings.key>=ImGuiKey_NamedKey_BEGIN && settings.key<=ImGuiKey_MouseX2 &&
            !(settings.key>=ImGuiKey_GamepadStart && settings.key<ImGuiKey_MouseLeft);
        const bool held=validKey && ImGui::IsKeyDown(settings.key);
        std::lock_guard<std::mutex> lock(stateMutex);
        auto stop=[&](const char* reason){aimGate.Reset(held);aimLocalPawn=0;aimStatus=reason;};
        if(!settings.enabled){stop("Aimbot: disabled");return;}
        if(inputBlocked){aimGate.Reset(held);aimLocalPawn=0;return;}
        if(!validKey || !settings.players){stop("Aimbot: choose an aim key and enable Target Players");return;}
        if(settings.visibilityCheck || settings.smokeCheck || settings.flashCheck ||
            settings.silentAim || settings.autoStop) {
            stop("Aimbot: disable unsupported advanced options");return;
        }
        if(settings.hitboxes<1 || settings.hitboxes>31 || settings.mode<0 || settings.mode>1 ||
            !std::isfinite(settings.fov) || settings.fov<1 || settings.fov>180 ||
            !std::isfinite(settings.smoothness) || settings.smoothness<1 || settings.smoothness>10) {
            stop("Aimbot: invalid settings");return;
        }
        const ULONGLONG now=GetTickCount64();
        if(!attach(game,now)){aimGate.Reset(held);aimLocalPawn=0;aimStatus="Aimbot: "+status;return;}
        const auto offsets=attachedOffsets;
        if(!offsets || !build_compatibility::SupportsRuntimeLayout(offsets->build) ||
            attachedPid!=GetCurrentProcessId()) {
            stop("Aimbot: resolved offsets for a supported build required");return;
        }
        const bool useIndexedBones=offsets->build==build_compatibility::schemaLayoutBuild;
        auto field=[&](const char* name){const auto it=offsets->fields.find(name);return it==offsets->fields.end()?uintptr_t(0):it->second;};
        const uintptr_t modelState=field("CSkeletonInstance::m_modelState");
        if(useIndexedBones && !modelState){stop("Aimbot: skeleton schema unresolved");return;}
        const uintptr_t lifeOffset=field("C_BaseEntity::m_lifeState");
        const uintptr_t immunityOffset=field("C_CSPlayerPawn::m_bGunGameImmunity");
        if(!lifeOffset || !immunityOffset){stop("Aimbot: life or immunity schema unresolved");return;}
        if(!kViewAngles || kViewAngles!=offsets->Global("dwViewAngles")){stop("Aimbot: view-angle binding unresolved");return;}
        if(now>=pollAt){pollAt=now+20;update();}
        uintptr_t local=0,node=0,list=0;
        int health=0;std::uint8_t life=1,team=0;
        Vec3 origin{};
        aim_core::Angles angles{};
        if(!entityList || !read(client+kEntityList,list) || list!=entityList ||
            !read(client+kLocalPawn,local) || !local || !read(local+kScene,node) || !node || node!=localNode ||
            !read(local+kHealth,health) || health<=0 || health>100 || !read(local+lifeOffset,life) || life!=0 ||
            !read(local+kTeam,team) || (team!=2 && team!=3) || !read(node+kOrigin,origin) ||
            !read(client+kViewAngles,angles)) {
            stop("Aimbot: waiting for a live local player");return;
        }
        auto finite=[](Vec3 v){return aim_core::Finite({v.x,v.y,v.z});};
        if(!finite(origin) || !std::isfinite(angles.pitch) || !std::isfinite(angles.yaw) ||
            std::abs(angles.pitch)>89.5f || std::abs(angles.yaw)>360.f) {
            stop("Aimbot: invalid camera data");return;
        }
        const aim_core::Angles current{angles.pitch,aim_core::Wrap(angles.yaw)};
        const uintptr_t viewOffset=field("C_BaseModelEntity::m_vecViewOffset");
        Vec3 offset{};
        aim_core::Vec3 eye{};
        // CNetworkViewOffsetVector stores three quantized floats after a 16-byte header.
        if(viewOffset && read(local+viewOffset+0x10,offset.x) &&
            read(local+viewOffset+0x18,offset.y) && read(local+viewOffset+0x20,offset.z) &&
            finite(offset) &&
            std::hypot(offset.x,offset.y)<=32.f && offset.z>=16.f && offset.z<=80.f) {
            eye={origin.x+offset.x,origin.y+offset.y,origin.z+offset.z};
        } else {
            float cameraMatrix[16]{};
            if(!read(client+kViewMatrix,cameraMatrix)) {
                stop("Aimbot: eye position unavailable");return;
            }
            const auto camera=arctic::grenades::CameraFromViewProjection(cameraMatrix,{origin.x,origin.y,origin.z});
            if(!camera || aim_core::Error(current,{camera->angles.pitch,camera->angles.yaw})>5.f) {
                stop("Aimbot: waiting for a matching first-person camera");return;
            }
            eye={camera->eye.x,camera->eye.y,camera->eye.z};
        }
        if(aimLocalPawn!=local){aimGate.Reset(held);aimLocalPawn=local;}
        if(!aimGate.Active(true,held,settings.mode)){aimStatus="Aimbot: waiting for aim key";return;}
        static const char* bones[]={"head","neck_0","spine_2","spine_0","pelvis"};
        // Standard player rig indices for the build without a verified named-bone ABI.
        static constexpr int boneIndices[]={6,5,4,2,0};
        const uintptr_t boneArrayOffset=useIndexedBones?modelState+0x80:0x1c0;
        aim_core::Selection selection(settings.fov*.5f,settings.targetLock?aimGate.target:0);
        const Player* best=nullptr;aim_core::Angles desired{};int chosenHitbox=0;
        for(const auto& candidate:players) {
            std::uint32_t handle=0;uintptr_t currentNode=0,boneArray=0;
            Vec3 position{},point{};std::uint8_t dormant=1,immune=1,targetLife=1,targetTeam=0;
            int targetHealth=0;
            if(!read(candidate.controller+kPawnHandle,handle) || handle!=candidate.pawnHandle ||
                resolve(list,handle)!=candidate.pawn || candidate.pawn==local ||
                !read(candidate.pawn+kScene,currentNode) || currentNode!=candidate.node ||
                !read(currentNode+kDormant,dormant) || dormant ||
                !read(candidate.pawn+kHealth,targetHealth) || targetHealth<=0 || targetHealth>100 ||
                !read(candidate.pawn+lifeOffset,targetLife) || targetLife!=0 ||
                !read(candidate.pawn+immunityOffset,immune) || immune!=0 ||
                !read(candidate.pawn+kTeam,targetTeam) ||
                !aim_core::TeamAllowed(settings.players,settings.enemiesOnly,settings.team,team,targetTeam) ||
                !read(currentNode+kOrigin,position) || !finite(position) ||
                !read(currentNode+boneArrayOffset,boneArray) || !boneArray)continue;
            float closest=selection.radius;
            aim_core::Angles closestAngles{};
            int closestHitbox=-1;
            for(int i=0;i<IM_ARRAYSIZE(bones);++i) {
                if(!(settings.hitboxes&(1<<i)))continue;
                const int bone=useIndexedBones?boneIndices[i]:NamedBone(candidate.pawn,client+build_compatibility::fixedBoneLookupOffset,bones[i]);
                if(bone<0 || !read(boneArray+uintptr_t(bone)*32,point) || !finite(point) ||
                    std::hypot(point.x-position.x,point.y-position.y,point.z-position.z)>160.f)continue;
                aim_core::Angles target;
                if(!aim_core::LookAt(eye,{point.x,point.y,point.z},target))continue;
                const float error=aim_core::Error(current,target);
                if(error<closest){closest=error;closestAngles=target;closestHitbox=i;}
            }
            if(closestHitbox>=0 && selection.Consider(candidate.pawnHandle,closest)) {
                best=&candidate;desired=closestAngles;chosenHitbox=closestHitbox;
            }
        }
        if(!best){aimGate.ClearTarget();aimStatus="Aimbot: no eligible target in FOV";return;}
        if(!aimGate.Ready(best->pawnHandle,now,settings.reactionDelay)) {
            aimStatus="Aimbot: reaction delay";return;
        }
        // Recheck identity/liveness and the published offset snapshot before the sole write.
        uintptr_t currentLocal=0;std::uint32_t handle=0;int build=0,targetHealth=0;
        std::uint8_t targetLife=1,immune=1;
        aim_core::Angles latest{};
        if(runtime_offsets::Current()!=offsets || !read(engine+kBuildNumber,build) || build!=offsets->build ||
            !read(client+kLocalPawn,currentLocal) || currentLocal!=local ||
            !read(local+kHealth,health) || health<=0 || !read(local+lifeOffset,life) || life!=0 ||
            !read(best->controller+kPawnHandle,handle) || handle!=best->pawnHandle || resolve(list,handle)!=best->pawn ||
            !read(best->pawn+kHealth,targetHealth) || targetHealth<=0 ||
            !read(best->pawn+lifeOffset,targetLife) || targetLife!=0 ||
            !read(best->pawn+immunityOffset,immune) || immune!=0 ||
            !read(client+kViewAngles,latest) || !std::isfinite(latest.pitch) || !std::isfinite(latest.yaw) ||
            std::abs(latest.pitch)>89.5f || std::abs(latest.yaw)>360.f ||
            aim_core::Error({latest.pitch,aim_core::Wrap(latest.yaw)},desired)>settings.fov*.5f) {
            stop("Aimbot: game state changed");return;
        }
        bool recoilUnavailable=false;
        if(settings.recoilControl && (settings.recoilX>0.f || settings.recoilY>0.f)) {
            aim_core::Angles punch{};
            recoilUnavailable=!ReadAimPunch(*offsets,local,punch);
            if(!recoilUnavailable)desired=aim_core::CompensateRecoil(desired,punch,settings.recoilX,settings.recoilY);
        }
        const auto next=aim_core::HumanisedSmooth({latest.pitch,aim_core::Wrap(latest.yaw)},
            desired,settings.smoothness,ImGui::GetIO().DeltaTime,settings.humanisation);
        if(!std::isfinite(next.pitch) || !std::isfinite(next.yaw) ||
            !local_memory::Write(client+kViewAngles,&next,sizeof(next))) {
            stop("Aimbot: view-angle write unavailable");return;
        }
        aimStatus=std::string("Aimbot: tracking ")+bones[chosenHitbox];
        if(recoilUnavailable)aimStatus+=" | recoil data unavailable";
    }

    void DrawRecoilVisual(HWND game) {
        if(!base_ui::GetLiveAimSettings().recoilVisual)return;
        aim_core::Angles view{},punch{};
        float projection[16]{};
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            if(!attach(game,GetTickCount64()) || !attachedOffsets)return;
            uintptr_t pawn=0;
            int health=0;
            if(!read(client+kLocalPawn,pawn) || !pawn || !read(pawn+kHealth,health) || health<=0 || health>100 ||
                !ReadAimPunch(*attachedOffsets,pawn,punch) || std::hypot(punch.pitch,punch.yaw)<.01f ||
                !read(client+kViewAngles,view) || !std::isfinite(view.pitch) || !std::isfinite(view.yaw) ||
                !read(client+kViewMatrix,projection))return;
        }
        const ImVec2 size=ImGui::GetIO().DisplaySize;
        // Project directions without translation and measure the difference
        // so recoil already present in the rendered camera is not counted twice.
        const auto projectDirection=[&](aim_core::Angles angles,ImVec2& out) {
            constexpr float radians=3.14159265f/180.f;
            const float pitch=angles.pitch*radians,yaw=angles.yaw*radians;
            const Vec3 direction{std::cos(pitch)*std::cos(yaw),std::cos(pitch)*std::sin(yaw),-std::sin(pitch)};
            const auto dot=[&](int i){return projection[i]*direction.x+projection[i+1]*direction.y+projection[i+2]*direction.z;};
            const float w=dot(12);
            if(!std::isfinite(w) || w<.01f)return false;
            out={dot(0)/w,-dot(4)/w};
            return std::isfinite(out.x) && std::isfinite(out.y);
        };
        ImVec2 base{},shifted{};
        const aim_core::Angles recoiled=aim_core::ClampAngles({view.pitch+2.f*punch.pitch,view.yaw+2.f*punch.yaw});
        if(!projectDirection(view,base) || !projectDirection(recoiled,shifted))return;
        const ImVec2 center{(1.f+shifted.x-base.x)*size.x*.5f,(1.f+shifted.y-base.y)*size.y*.5f};
        if(center.x<0 || center.x>size.x || center.y<0 || center.y>size.y)return;
        auto* draw=ImGui::GetBackgroundDrawList();
        draw->AddCircle(center,5.f,IM_COL32(0,0,0,225),16,3.f);
        draw->AddCircle(center,5.f,IM_COL32(255,202,90,255),16,1.5f);
    }

#ifdef _WIN32
    enum class TriggerCheck { Ready, NoHead, LowChance, Unavailable };
    TriggerCheck CheckTriggerShot(const runtime_offsets::Snapshot& offsets,uintptr_t list,
                                  uintptr_t local,const Player& target,const base_ui::LiveTriggerSettings& settings) {
        if(!settings.headOnly && settings.hitchance<=0.f)return TriggerCheck::Ready;
        const auto field=[&](const char* name) {
            const auto it=offsets.fields.find(name);
            return it==offsets.fields.end()?uintptr_t(0):it->second;
        };
        const auto viewOffset=field("C_BaseModelEntity::m_vecViewOffset");
        uintptr_t localNode=0,targetNode=0;
        Vec3 origin{},eyeOffset{},targetOrigin{};
        aim_core::Angles view{},punch{};
        const auto finite=[](Vec3 v){return aim_core::Finite({v.x,v.y,v.z});};
        if(!viewOffset || !read(local+kScene,localNode) || !localNode || !read(localNode+kOrigin,origin) ||
            !read(local+viewOffset+0x10,eyeOffset.x) || !read(local+viewOffset+0x18,eyeOffset.y) ||
            !read(local+viewOffset+0x20,eyeOffset.z) || !finite(origin) || !finite(eyeOffset) ||
            std::hypot(eyeOffset.x,eyeOffset.y)>32.f || eyeOffset.z<16.f || eyeOffset.z>80.f ||
            !read(target.pawn+kScene,targetNode) || !targetNode || targetNode!=target.node ||
            !read(targetNode+kOrigin,targetOrigin) || !finite(targetOrigin) ||
            !read(client+kViewAngles,view) || !std::isfinite(view.pitch) || !std::isfinite(view.yaw))
            return TriggerCheck::Unavailable;
        if(ReadAimPunch(offsets,local,punch)) {
            view.pitch+=2.f*punch.pitch;
            view.yaw+=2.f*punch.yaw;
        }
        const Vec3 eye{origin.x+eyeOffset.x,origin.y+eyeOffset.y,origin.z+eyeOffset.z};
        Vec3 head{},low{},high{};
        if(settings.headOnly) {
            const auto modelState=field("CSkeletonInstance::m_modelState");
            uintptr_t bones=0;
            if(!modelState || !read(targetNode+modelState+0x80,bones) || !bones ||
                !read(bones+6*32,head) || !finite(head) ||
                std::hypot(head.x-targetOrigin.x,head.y-targetOrigin.y,head.z-targetOrigin.z)>100.f)
                return TriggerCheck::Unavailable;
            head.z+=2.f;
        } else {
            uintptr_t collision=0;
            if(!read(target.pawn+kCollision,collision) || !collision ||
                !read(collision+kBoundsMin,low) || !read(collision+kBoundsMax,high) || !finite(low) || !finite(high) ||
                low.x>=high.x || low.y>=high.y || low.z>=high.z ||
                high.x-low.x>80.f || high.y-low.y>80.f || high.z-low.z>100.f)
                return TriggerCheck::Unavailable;
        }
        constexpr float radians=3.14159265359f/180.f;
        const float pitch=view.pitch*radians,yaw=view.yaw*radians;
        const float cp=std::cos(pitch),sp=std::sin(pitch),cy=std::cos(yaw),sy=std::sin(yaw);
        const Vec3 forward{cp*cy,cp*sy,-sp},right{-sy,cy,0.f},up{sp*cy,sp*sy,cp};
        const auto hits=[&](Vec3 ray) {
            if(settings.headOnly) {
                const Vec3 delta{head.x-eye.x,head.y-eye.y,head.z-eye.z};
                const float along=delta.x*ray.x+delta.y*ray.y+delta.z*ray.z;
                constexpr float radius=4.f;
                return along>0.f && delta.x*delta.x+delta.y*delta.y+delta.z*delta.z-
                    along*along/(ray.x*ray.x+ray.y*ray.y+ray.z*ray.z)<=radius*radius;
            }
            const float starts[]={eye.x-targetOrigin.x,eye.y-targetOrigin.y,eye.z-targetOrigin.z};
            const float directions[]={ray.x,ray.y,ray.z};
            const float mins[]={low.x,low.y,low.z},maxs[]={high.x,high.y,high.z};
            float entry=0.f,exit=8192.f;
            for(int i=0;i<3;++i) {
                if(std::abs(directions[i])<.00001f) {
                    if(starts[i]<mins[i] || starts[i]>maxs[i])return false;
                    continue;
                }
                const float a=(mins[i]-starts[i])/directions[i],b=(maxs[i]-starts[i])/directions[i];
                entry=std::max(entry,std::min(a,b));exit=std::min(exit,std::max(a,b));
                if(entry>exit)return false;
            }
            return true;
        };
        if(settings.headOnly && !hits(forward))return TriggerCheck::NoHead;
        if(settings.hitchance<=0.f)return TriggerCheck::Ready;
        const auto penaltyOffset=field("C_CSWeaponBase::m_fAccuracyPenalty");
        uintptr_t services=0;
        std::uint32_t handle=0;
        float penalty=0.f;
        if(!penaltyOffset || !read(local+kWeaponServices,services) || !services ||
            !read(services+kActiveWeapon,handle) || !handle || handle==0xffffffffu)
            return TriggerCheck::Unavailable;
        const auto weapon=resolve(list,handle);
        if(!weapon || !read(weapon+penaltyOffset,penalty) || !std::isfinite(penalty) || penalty<0.f || penalty>1.f)
            return TriggerCheck::Unavailable;
        // This disk uses the live accuracy penalty as a spread proxy.
        constexpr int samples=64;
        const float spread=std::max(.002f,penalty);
        int count=0;
        for(int i=0;i<samples;++i) {
            const float radius=spread*std::sqrt((i+.5f)/samples);
            const float angle=2.39996323f*i;
            const float x=radius*std::cos(angle),y=radius*std::sin(angle);
            if(hits({forward.x+x*right.x+y*up.x,forward.y+x*right.y+y*up.y,forward.z+x*right.z+y*up.z}))++count;
        }
        return count*100.f>=settings.hitchance*samples?TriggerCheck::Ready:TriggerCheck::LowChance;
    }
#endif

    const char* TriggerStatus() { return triggerStatus.c_str(); }

    // Release the click even if frame presentation pauses after a press.
    void MaintainTriggerInput() {
#ifdef _WIN32
        std::lock_guard<std::mutex> lock(stateMutex);
        if(triggerReleaseAt && GetTickCount64()>=triggerReleaseAt)ReleaseTriggerInput();
#endif
    }

    void UpdateTrigger(HWND game,bool inputBlocked) {
#ifdef _WIN32
        const auto settings=base_ui::GetLiveTriggerSettings();
        const bool validKey=settings.key>=ImGuiKey_NamedKey_BEGIN && settings.key<=ImGuiKey_MouseX2 &&
            settings.key!=ImGuiKey_MouseLeft &&
            !(settings.key>=ImGuiKey_GamepadStart && settings.key<ImGuiKey_MouseLeft);
        const bool held=validKey && ImGui::IsKeyDown(settings.key);
        const ULONGLONG now=GetTickCount64();
        std::lock_guard<std::mutex> lock(stateMutex);
        auto stop=[&](const char* reason) {
            triggerGate.Reset(held);triggerLocalPawn=0;triggerStatus=reason;
        };
        const bool paused=inputBlocked || GetForegroundWindow()!=game;
        const bool blocked=!settings.enabled || paused;
        if(triggerReleaseAt && (blocked || now>=triggerReleaseAt)) {
            if(!ReleaseTriggerInput()){stop("Triggerbot: fire release failed");return;}
            if(!blocked)return;
        }
        if(!settings.enabled){stop("Triggerbot: disabled");return;}
        if(paused){triggerGate.Reset(held);triggerLocalPawn=0;return;}
        if(triggerReleaseAt)return;
        if(!validKey){stop("Triggerbot: choose a key other than Mouse 1");return;}
        if(!std::isfinite(settings.delay) || settings.delay<0.f || settings.delay>500.f) {
            stop("Triggerbot: invalid delay");return;
        }
        if(!attach(game,now) || !attachedOffsets ||
            !build_compatibility::SupportsRuntimeLayout(attachedOffsets->build)) {
            stop("Triggerbot: waiting for supported runtime offsets");return;
        }
        const auto offsets=attachedOffsets;
        const auto indexOffset=offsets->fields.find("C_CSPlayerPawn::m_iIDEntIndex");
        const auto lifeOffset=offsets->fields.find("C_BaseEntity::m_lifeState");
        const auto immunityOffset=offsets->fields.find("C_CSPlayerPawn::m_bGunGameImmunity");
        if(indexOffset==offsets->fields.end() || lifeOffset==offsets->fields.end() ||
            immunityOffset==offsets->fields.end() || !indexOffset->second || !lifeOffset->second ||
            !immunityOffset->second) {stop("Triggerbot: crosshair schema unresolved");return;}
        uintptr_t local=0;
        int health=0;
        std::uint8_t team=0,life=1;
        if(!read(client+kLocalPawn,local) || !local || !read(local+kHealth,health) ||
            health<=0 || health>100 || !read(local+kTeam,team) || (team!=2 && team!=3) ||
            !read(local+lifeOffset->second,life) || life!=0) {
            stop("Triggerbot: waiting for a live local player");return;
        }
        if(triggerLocalPawn!=local){triggerGate.Reset(held);triggerLocalPawn=local;}
        if(!triggerGate.Active(true,held,settings.mode)){triggerStatus="Triggerbot: waiting for trigger key";return;}
        if(GetAsyncKeyState(VK_LBUTTON)&0x8000) {
            triggerGate.ClearTarget();triggerStatus="Triggerbot: manual fire";return;
        }
        if(now>=pollAt){pollAt=now+20;update();}
        uintptr_t list=0;
        int index=0;
        if(!entityList || !read(client+kEntityList,list) || list!=entityList ||
            !read(local+indexOffset->second,index) || index<=0 || index>0x7fff) {
            triggerGate.ClearTarget();triggerStatus="Triggerbot: no enemy under crosshair";return;
        }
        const auto target=resolve(list,static_cast<unsigned>(index));
        const auto player=std::find_if(players.begin(),players.end(),[target](const Player& p){return p.pawn==target;});
        std::uint32_t handle=0;
        std::uint8_t targetTeam=0,immune=1;
        int targetHealth=0;
        if(!target || player==players.end() || !read(player->controller+kPawnHandle,handle) ||
            handle!=player->pawnHandle || resolve(list,handle)!=target ||
            !read(target+kTeam,targetTeam) || (targetTeam!=2 && targetTeam!=3) || targetTeam==team ||
            !read(target+kHealth,targetHealth) || targetHealth<=0 || targetHealth>100 ||
            !read(target+lifeOffset->second,life) || life!=0 ||
            !read(target+immunityOffset->second,immune) || immune!=0) {
            triggerGate.ClearTarget();triggerStatus="Triggerbot: no eligible enemy under crosshair";return;
        }
        if(!std::isfinite(settings.hitchance) || settings.hitchance<0.f || settings.hitchance>100.f) {
            stop("Triggerbot: invalid hit chance");return;
        }
        const auto shot=CheckTriggerShot(*offsets,list,local,*player,settings);
        if(shot!=TriggerCheck::Ready) {
            triggerGate.ClearTarget();
            triggerStatus=shot==TriggerCheck::NoHead?"Triggerbot: crosshair outside head":
                shot==TriggerCheck::LowChance?"Triggerbot: below estimated hit chance":"Triggerbot: aim or accuracy data unavailable";
            return;
        }
        if(!triggerGate.Ready(handle,now,static_cast<int>(std::ceil(settings.delay)))) {
            triggerStatus="Triggerbot: fire delay";return;
        }
        uintptr_t latestLocal=0;
        int latestIndex=0,build=0;
        if(runtime_offsets::Current()!=offsets || !read(engine+kBuildNumber,build) || build!=offsets->build ||
            !read(client+kLocalPawn,latestLocal) || latestLocal!=local ||
            !read(local+indexOffset->second,latestIndex) || latestIndex!=index ||
            GetForegroundWindow()!=game || (GetAsyncKeyState(VK_LBUTTON)&0x8000)) {
            triggerGate.ClearTarget();triggerStatus="Triggerbot: game or input changed";return;
        }
        if(SendTriggerInput(MOUSEEVENTF_LEFTDOWN)) {
            triggerReleaseAt=now+10;
            triggerGate.ClearTarget();
            triggerStatus="Triggerbot: fired";
        } else {
            triggerGate.ClearTarget();
            triggerStatus="Triggerbot: fire input unavailable";
        }
#else
        (void)game;(void)inputBlocked;
#endif
    }

bool ChamsTargets(std::vector<ChamsTarget>& output) {
    const auto settings=base_ui::GetLiveEspSettings();
    std::lock_guard<std::mutex> lock(stateMutex);
    output.clear();
    if(!process || !settings.enabled || !entityList || !localNode ) return false;
    Vec3 local{};
    if(!read(localNode+kOrigin,local)) return false;
    for(const auto& p:players) {
        if(settings.teamCheck && p.team==localTeam) continue;
        Vec3 pos{};
        if(!read(p.node+kOrigin,pos)) continue;
        const float dx=pos.x-local.x,dy=pos.y-local.y,dz=pos.z-local.z;
        const float distance=std::sqrt(dx*dx+dy*dy+dz*dz)*0.0254f;
        // Chams follows available player models, independently of the ESP label range.
        if(!std::isfinite(distance)) continue;
        output.push_back({p.pawn,p.controller,p.pawnHandle});
    }
    return true;
}

    void Render(HWND game) {
        const ULONGLONG now = GetTickCount64();
        CheckCollisionMesh(now);
        const base_ui::LiveEspSettings settings = base_ui::GetLiveEspSettings();
        if (!settings.enabled) {
            std::lock_guard<std::mutex> lock(stateMutex);
            tintSettings.experimentalTint=false;
            clearTint();
            const auto aim=base_ui::GetLiveAimSettings();
            if(!aim.enabled && !aim.recoilVisual && !base_ui::GetLiveTriggerSettings().enabled){disconnect();retryAt=0;}
            status="ESP: disabled";trajectoryStatus="Trajectory: enable ESP first";return;
        }


        if (previousFrame && now >= previousFrame) frameMs = float(now - previousFrame);
        previousFrame = now;
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            if (!attach(game, now)) { tintSettings.experimentalTint = false;return; }
            if (now >= pollAt) { pollAt = now + 50;update(); }
            tintSettings = settings;
            if (!settings.experimentalTint && tintProcess) clearTint();
            if ((settings.experimentalTint) && !tintWorker.joinable()) {
                tintWorkerStop = false;
                tintWorker = std::thread(runTintWorker);
            }
        }

        tintWake.notify_one();

        if (settings.droppedWeapons || settings.hostages || settings.droppedBomb) {
            if (now >= worldPollAt) { worldPollAt = now + 250;updateWeapons(); }
        }
        else { weapons.clear();worldPollAt = 0;worldHighest=worldNamedWeapons=0; }

        // Refresh the camera each frame; player polling remains throttled.
        float currentView[16]{};
        bool currentViewValid=false;

        if (read(client + kViewMatrix, currentView)) {
            bool valid = true;
            for (float v : currentView) if (!std::isfinite(v)) { valid = false;break; }
            if (valid) {std::copy(currentView, currentView + 16, matrix);currentViewValid=true;}
        }

        const ImVec2 size = ImGui::GetIO().DisplaySize;

        Vec3 localPosition{};

        const bool haveLocal = read(localNode + kOrigin, localPosition) && localNode &&
            std::isfinite(localPosition.x) && std::isfinite(localPosition.y) && std::isfinite(localPosition.z);

        ImDrawList* draw = ImGui::GetBackgroundDrawList();

        int projected = 0;

        Vec3 viewAngles{};

        const bool haveViewAngles = read(client + kViewAngles, viewAngles) &&
            std::isfinite(viewAngles.x) && std::isfinite(viewAngles.y) &&
            std::isfinite(viewAngles.z) && std::abs(viewAngles.x) <= 89.5f &&
            std::abs(viewAngles.y) <= 360.0f;
        const bool showRadar = settings.radar && haveLocal && haveViewAngles;

        // Estimate player movement at ~20Hz. Low-pass the sampled speed rather
        // than jumping instantly between a raw sample and zero every poll.
        if (haveLocal) {
            if (!lastLocalSampleAt) {
                lastLocalSample = localPosition;
                lastLocalSampleAt = now;
                localThrowVelocity = {};
            } else if (now > lastLocalSampleAt && now - lastLocalSampleAt >= 50) {
                const ULONGLONG delta = now - lastLocalSampleAt;
                Vec3 target{};
                if (delta <= 200) {
                    const float invDt = 1000.0f / float(delta);
                    const Vec3 v{(localPosition.x - lastLocalSample.x)*invDt,
                        (localPosition.y - lastLocalSample.y)*invDt,
                        (localPosition.z - lastLocalSample.z)*invDt};
                    const float speedSq = v.x*v.x + v.y*v.y + v.z*v.z;
                    if (std::isfinite(speedSq) && speedSq <= 400.0f*400.0f)
                        target = v;
                }
                // 125ms time constant suppresses jitter from discretised
                // player positions without forcing a stop on every sample.
                const float alpha = 1.0f - std::exp(-float(delta)/125.0f);
                localThrowVelocity.x += (target.x-localThrowVelocity.x)*alpha;
                localThrowVelocity.y += (target.y-localThrowVelocity.y)*alpha;
                localThrowVelocity.z += (target.z-localThrowVelocity.z)*alpha;
                lastLocalSample = localPosition;
                lastLocalSampleAt = now;
            }
        } else {
            localThrowVelocity = {};
            lastLocalSampleAt = 0;
            trajectoryFilter = {};
        }

        const auto throwCamera=haveLocal && currentViewValid
            ? arctic::grenades::CameraFromViewProjection(matrix,{localPosition.x,localPosition.y,localPosition.z})
            : std::optional<arctic::grenades::CameraPose>{};
        // Mesh loading occurs off-thread; the main render loop only polls status.
        // Local-floor fallback explicitly lacks map walls and obstacles.
        if (!base_ui::GrenadePredictionEnabled()) {
            lastTrajectorySimulation=0;
            trajectoryFilter = {};
            trajectoryStatus = "Trajectory: disabled (ESP > Extra)";
        } else if (!haveLocal || (!haveViewAngles && !throwCamera) || !currentViewValid) {
            lastTrajectorySimulation=0;
            trajectoryFilter = {};
            trajectoryStatus = "Trajectory: waiting for player position / view angles";
        } else if (const auto kind = equippedGrenade()) {
            namespace gr = arctic::grenades;
            const gr::Angles rawAngles=throwCamera?throwCamera->angles:gr::Angles{viewAngles.x,viewAngles.y,viewAngles.z};
            const gr::Vec3 forward = gr::ForwardFromAngles(rawAngles);
            // Prefer one render-camera snapshot; only the release offset is
            // estimated. Invalid/third-person cameras use the player-eye fallback.
            const gr::Vec3 eye=throwCamera?throwCamera->eye:gr::Vec3{localPosition.x,localPosition.y,localPosition.z+64.0f};
            const Vec3 rawOrigin{eye.x+forward.x*16.0f,eye.y+forward.y*16.0f,eye.z+forward.z*16.0f};

            // Dampen the simulated throw state, not the camera/view matrix.
            // Angular differences use wraparound so crossing +/-180 won't
            // sweep the line through an entire circle.
            const int kindId = static_cast<int>(*kind);
            const float dx = rawOrigin.x-trajectoryFilter.origin.x;
            const float dy = rawOrigin.y-trajectoryFilter.origin.y;
            const float dz = rawOrigin.z-trajectoryFilter.origin.z;
            const bool stale = !trajectoryFilter.ready || trajectoryFilter.kind != kindId ||
                now < trajectoryFilter.updatedAt || now-trajectoryFilter.updatedAt > 250;
            const bool teleported = dx*dx+dy*dy+dz*dz > 160.0f*160.0f;
            if (stale || teleported) {
                lastTrajectorySimulation=0;
                trajectoryFilter.ready = true;
                trajectoryFilter.kind = kindId;
                trajectoryFilter.origin = rawOrigin;
                trajectoryFilter.inheritedVelocity = localThrowVelocity;
                trajectoryFilter.pitch = rawAngles.pitch;
                trajectoryFilter.yaw = rawAngles.yaw;
            } else {
                const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.001f, 0.05f);
                const float positionMix = 1.0f-std::exp(-dt/0.008f);
                const float angleMix = 1.0f-std::exp(-dt/0.012f);
                const float velocityMix = 1.0f-std::exp(-dt/0.045f);
                trajectoryFilter.origin.x += dx*positionMix;
                trajectoryFilter.origin.y += dy*positionMix;
                trajectoryFilter.origin.z += dz*positionMix;
                const float pitchDifference = rawAngles.pitch-trajectoryFilter.pitch;
                const float yawDifference = std::remainder(rawAngles.yaw-trajectoryFilter.yaw, 360.0f);
                // Don't visually drag an old trajectory across a large flick.
                if (std::abs(yawDifference) > 50.0f || std::abs(pitchDifference) > 35.0f) {
                    trajectoryFilter.pitch = rawAngles.pitch;
                    trajectoryFilter.yaw = rawAngles.yaw;
                } else {
                    trajectoryFilter.pitch += pitchDifference*angleMix;
                    trajectoryFilter.yaw += yawDifference*angleMix;
                }
                trajectoryFilter.inheritedVelocity.x += (localThrowVelocity.x-trajectoryFilter.inheritedVelocity.x)*velocityMix;
                trajectoryFilter.inheritedVelocity.y += (localThrowVelocity.y-trajectoryFilter.inheritedVelocity.y)*velocityMix;
                trajectoryFilter.inheritedVelocity.z += (localThrowVelocity.z-trajectoryFilter.inheritedVelocity.z)*velocityMix;
            }
            trajectoryFilter.updatedAt = now;
            const gr::Angles angles{trajectoryFilter.pitch, trajectoryFilter.yaw, rawAngles.roll};
            const gr::Vec3 origin{trajectoryFilter.origin.x,
                trajectoryFilter.origin.y, trajectoryFilter.origin.z};
            const gr::Vec3 inherited{trajectoryFilter.inheritedVelocity.x,
                trajectoryFilter.inheritedVelocity.y, trajectoryFilter.inheritedVelocity.z};
            const gr::Vec3 velocity = gr::ComputeInitialVelocity(angles,
                gr::DefaultThrowSpeed(*kind), 1.0f, inherited);
            const ImU32 arcColour = base_ui::GrenadePredictionColour();
            // Reproject and simulate the filtered throw every frame. A 35ms cache
            // visibly stepped against the live camera, especially while moving.
            {
                gr::CollisionProvider collision;
                if(collisionMesh) {
                    const auto mesh=collisionMesh;
                    // Deterministic geometry budget lives in TraceSphere. Wall-clock
                    // expiry made identical throws flicker under unrelated CPU load.
                    collision.hull=[mesh](gr::Vec3 a,gr::Vec3 b,float radius)->std::optional<gr::TraceResult> {
                        return mesh->TraceSphere(a,b,radius);
                    };
                } else collision=gr::MakeLocalFloorProvider(localPosition.z);
                gr::Vec3 launch=origin;
                bool launchAvailable=true;
                if(collisionMesh) {
                    // Keep the estimated release offset from passing through a nearby wall.
                    const auto release=collision.hull(eye,origin,gr::kHullRadius);
                    launchAvailable=bool(release);
                    if(release && release->hit)launch=release->end_pos+release->normal*0.01f;
                }
                if(launchAvailable)cachedGrenadeTrajectory=gr::Simulate(launch,velocity,*kind,collision);
                else {cachedGrenadeTrajectory={};cachedGrenadeTrajectory.reason=gr::EndReason::TraceUnavailable;}
                lastTrajectorySimulation=now;
            }

            const gr::Trajectory& trajectory=cachedGrenadeTrajectory;
            int drawn = 0;
            ImVec2 previous{};
            bool havePrevious = false;
            for(size_t i=0;i<trajectory.points.size();++i) {
                const gr::Vec3& point=trajectory.points[i];
                ImVec2 screen{};
                const bool projected=project({point.x,point.y,point.z},size,screen);
                // Preserve the smoothing patch's viewport segment clipping.
                if(projected && havePrevious) {
                    ImVec2 a=previous,b=screen;
                    const float dx=b.x-a.x,dy=b.y-a.y;
                    float t0=0.0f,t1=1.0f;
                    const auto clip=[&](float p,float q)->bool {
                        if(std::abs(p)<1.0e-6f)return q>=0.0f;
                        const float t=q/p;
                        if(p<0.0f)t0=std::max(t0,t);
                        else t1=std::min(t1,t);
                        return t0<=t1;
                    };
                    if(clip(-dx,a.x) && clip(dx,size.x-a.x) &&
                       clip(-dy,a.y) && clip(dy,size.y-a.y)) {
                        const ImVec2 clippedA(a.x+t0*dx,a.y+t0*dy);
                        const ImVec2 clippedB(a.x+t1*dx,a.y+t1*dy);
                        GrenadeGlow(draw,clippedA,clippedB,arcColour);
                        ++drawn;
                    }
                }
                havePrevious=projected;
                if(projected)previous=screen;
            }
            // Bounces and end marker are estimates, not engine-confirmed impacts.
            for(const auto& p:trajectory.bounces) {
                ImVec2 screen{};
                if(project({p.x,p.y,p.z},size,screen) &&
                   screen.x>=0 && screen.x<=size.x && screen.y>=0 && screen.y<=size.y) {
                    draw->AddCircleFilled(screen,4.0f,IM_COL32(0,0,0,220));
                    draw->AddCircle(screen,5.0f,arcColour,16,2.0f);
                }
            }
            if(trajectory.valid()) {
                // Plan-view reference radius at endpoint height. Does not claim a
                // terrain-clipped damage boundary or a physically simulated smoke/fire shape.
                const bool fire=*kind==gr::GrenadeKind::Molotov || *kind==gr::GrenadeKind::Incendiary;
                const float radius=fire && !trajectory.surface_detonation?0:gr::PreviewRadius(*kind);
                if(radius>0) {
                    ImVec2 last{};bool haveLast=false;
                    for(int j=0;j<=96;++j) {
                        const float theta=6.28318530718f*float(j)/96.0f;
                        const auto center=trajectory.end_pos;
                        ImVec2 ring{};
                        const bool ok=project({center.x+radius*std::cos(theta),
                            center.y+radius*std::sin(theta),center.z+1.0f},size,ring) &&
                            ring.x>=0 && ring.x<=size.x && ring.y>=0 && ring.y<=size.y;
                        if(ok && haveLast) {
                            draw->AddLine(last,ring,IM_COL32(0,0,0,180),4.0f);
                            draw->AddLine(last,ring,arcColour,2.0f);
                        }
                        haveLast=ok;if(ok)last=ring;
                    }
                }
                const auto& p=trajectory.end_pos;
                ImVec2 screen{};
                if(project({p.x,p.y,p.z},size,screen) &&
                   screen.x>=0 && screen.x<=size.x && screen.y>=0 && screen.y<=size.y) {
                    draw->AddCircleFilled(screen,3.5f,arcColour);
                    const std::string label=std::string(collisionMesh?"":"FLOOR ONLY | ")+
                        (fire && !trajectory.surface_detonation?"airborne timeout: no fire footprint":gr::RadiusLabel(*kind));
                    draw->AddText(ImVec2(screen.x+9.0f,screen.y+5.0f),IM_COL32(0,0,0,220),label.c_str());
                    draw->AddText(ImVec2(screen.x+8.0f,screen.y+4.0f),arcColour,label.c_str());
                }
            }
            const std::string collisionLabel=collisionMesh
                ? "hash-matched static physics OBJ (estimated simulation)" : "local-floor ONLY (approx; no walls)";
            trajectoryStatus=std::string("Trajectory: ")+grenadeLabel(*kind)+" "+collisionLabel+
                " | bounces: "+std::to_string(trajectory.bounces.size())+
                (drawn?" | preview":" | outside view")+
                (trajectory.valid()?std::string(" | ")+gr::RadiusLabel(*kind):" | incomplete: no radius")+
                (trajectory.reason==gr::EndReason::TraceUnavailable?" | trace unavailable":"")+
                (!collisionMesh
                  ? " | "+collisionError : "");
        } else {
            lastTrajectorySimulation=0;
            trajectoryFilter = {};
            trajectoryStatus = "Trajectory: equip a grenade to preview";
        }

        if(currentViewValid)DrawLiveAreas(draw,size,now,localPosition,haveLocal,settings.teamCheck);
        else ClearAreas();
        const ImVec2 radarCenter(112.f, 112.f);

        const float radarHalf = 90.f;

        if (showRadar) {
            draw->AddRectFilled(ImVec2(22.f, 22.f), ImVec2(202.f, 202.f), IM_COL32(5, 12, 25, 190), 5.f);
            draw->AddRect(ImVec2(22.f, 22.f), ImVec2(202.f, 202.f), IM_COL32(130, 155, 190, 180), 5.f);
            draw->AddLine(ImVec2(112.f, 26.f), ImVec2(112.f, 198.f), IM_COL32(130, 155, 190, 75));
            draw->AddLine(ImVec2(26.f, 112.f), ImVec2(198.f, 112.f), IM_COL32(130, 155, 190, 75));
            draw->AddCircleFilled(radarCenter, 3.f, IM_COL32(255, 255, 255, 255));
        }
        if (base_ui::SpectatorListEnabled()) {
            ImGui::SetNextWindowPos(ImVec2(24, 220), ImGuiCond_FirstUseEver);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.f, 9.f));
            ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(8,20,35,240));
            ImGui::PushStyleColor(ImGuiCol_TitleBg, IM_COL32(8,20,35,240));
            ImGui::PushStyleColor(ImGuiCol_TitleBgActive, IM_COL32(8,20,35,240));
            ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(43,97,157,178));
            ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(234,241,250,255));
            if (ImGui::Begin("Spectators", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse)) {
                const auto observerPawn = attachedOffsets ? attachedOffsets->Field("CCSPlayerController::m_hObserverPawn") : 0;
                const auto observerServices = attachedOffsets ? attachedOffsets->Field("C_BasePlayerPawn::m_pObserverServices") : 0;
                const auto observerTarget = attachedOffsets ? attachedOffsets->Field("CPlayer_ObserverServices::m_hObserverTarget") : 0;
                uintptr_t local = 0;
                int spectators = 0;
                if (!observerPawn || !observerServices || !observerTarget) {
                    ImGui::TextDisabled("Waiting for observer schema");
                } else if (entityList && read(client + kLocalPawn, local) && local) {
                    for (unsigned i = 1; i <= 64; ++i) {
                        const auto controller = resolve(entityList, i);
                        std::uint32_t handle = 0, target = 0;
                        uintptr_t services = 0;
                        if (!controller || !read(controller + observerPawn, handle) || handle == 0xffffffffu) continue;
                        const auto pawn = resolve(entityList, handle);
                        if (!pawn || pawn == local || !read(pawn + observerServices, services) || !services ||
                            !read(services + observerTarget, target) || target == 0xffffffffu ||
                            resolve(entityList, target) != local) continue;
                        char name[128]{};
                        SIZE_T bytes = 0;
                        if (ReadProcessMemory(process, reinterpret_cast<LPCVOID>(controller + kPlayerName),
                            name, sizeof(name) - 1, &bytes) && bytes && name[0]) {
                            ImGui::TextUnformatted(name);
                            ++spectators;
                        }
                    }
                    if (!spectators) ImGui::TextDisabled("No spectators");
                } else ImGui::TextDisabled("Waiting for local player");
            }
            ImGui::End();
            ImGui::PopStyleColor(5);
            ImGui::PopStyleVar(3);
        }
        int worldTags=0; std::string worldSkip;
        for (const WorldWeapon& weapon : weapons) {
            std::uint8_t dormant = 0; Vec3 pos{};
            // The menu owns the three presentation modes. Hostages retain their toggle.
            const int worldMode = weapon.kind==2 ? (settings.hostages ? 1 : 0)
                : base_ui::GetWorldLabelMode(weapon.kind);
            if (worldMode==0) { worldSkip=weapon.name+": display disabled"; continue; }

            if (((weapon.kind == 0 || weapon.kind == 3) && !IsUnownedWeapon(weapon.entity, entityList)) ||
                !read(weapon.node + kDormant, dormant) || dormant || !read(weapon.node + kOrigin, pos) ||
                !std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z)) { worldSkip=weapon.name+": ownership or scene state"; continue; }

            if (haveLocal && settings.maxDistance > 0.f) {
                const float dx = pos.x - localPosition.x, dy = pos.y - localPosition.y, dz = pos.z - localPosition.z;
                if (std::sqrt(dx * dx + dy * dy + dz * dz) * 0.0254f > settings.maxDistance) { worldSkip=weapon.name+": out of range"; continue; }
            }
            ImVec2 screen;

            if (!project(pos, size, screen) || screen.x<0 || screen.x>size.x || screen.y<0 || screen.y>size.y) { worldSkip=weapon.name+": off screen"; continue; }
            const ImU32 colour = weapon.kind == 2 ? settings.hostageColour :
                weapon.kind == 3 ? settings.bombColour : settings.weaponWorldColour;
            ImVec2 boxMin,boxMax;
            float tagTop=screen.y;
            if(projectWorldBounds(weapon,pos,size,boxMin,boxMax)) {
                if(weapon.kind==2)esp_style::Box2D(draw,boxMin,boxMax,colour);
                screen.x=(boxMin.x+boxMax.x)*.5f;
                tagTop=boxMin.y;
            }
            std::string label=weapon.name;
            if(weapon.kind==0)std::replace(label.begin(),label.end(),'_',' ');
            if(weapon.kind!=2)label=UppercaseLabel(std::move(label));
            if(weapon.kind==2) {
                // Keep the current hostage presentation unchanged.
                const ImVec2 measure=ImGui::CalcTextSize(label.c_str());
                draw->AddText(ImVec2(screen.x-measure.x*.5f,tagTop),colour,label.c_str());
            } else {
                ++worldTags;
                esp_style::WorldTag(draw,ImGui::GetFont(),12.f,label.c_str(),screen.x,
                    tagTop-4.f,colour,worldMode,csgo_icons::font,csgo_icons::Glyph(weapon.kind==3 ? "c4" : label));
            }
        }

        for (const Player& p : players) {
            if (settings.teamCheck && p.team == localTeam)continue;

            Vec3 position{};

            if (!read(p.node + kOrigin, position) || !std::isfinite(position.x) ||
                !std::isfinite(position.y) || !std::isfinite(position.z)) continue;
            float distanceMetres = 0.f;

            if (haveLocal) {
                const float dx = position.x - localPosition.x, dy = position.y - localPosition.y, dz = position.z - localPosition.z;
                distanceMetres = std::sqrt(dx * dx + dy * dy + dz * dz) * 0.0254f;
                if (settings.maxDistance > 0.f && distanceMetres > settings.maxDistance) continue;
            }

            if (showRadar) {
                const float yaw = viewAngles.y * 0.01745329252f, dx = position.x - localPosition.x, dy = position.y - localPosition.y;
                const float forward = dx * std::cos(yaw) + dy * std::sin(yaw);
                const float right = dx * std::sin(yaw) - dy * std::cos(yaw);
                const float scale = (radarHalf - 6.f) / (std::max(settings.maxDistance, 1.f) / 0.0254f);
                const float rx = right * scale, ry = -forward * scale;
                if (std::abs(rx) <= radarHalf - 4.f && std::abs(ry) <= radarHalf - 4.f)
                    draw->AddCircleFilled(ImVec2(radarCenter.x + rx, radarCenter.y + ry), 3.f, settings.radarColour);
            }

            auto& m = motion[p.node];

            if (!m.initialized) { m.pos = position; m.changed = now; m.initialized = true; }
            else {
                float dx = position.x - m.pos.x, dy = position.y - m.pos.y, dz = position.z - m.pos.z;
                float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (distance > 0.01f && now > m.changed) {
                    float dt = float(now - m.changed) / 1000.f;
                    sampleMs = float(now - m.changed);
                    float speed = distance / dt;
                    if (dt <= 0.2f && speed <= 400.f) m.velocity = { dx / dt,dy / dt,dz / dt };
                    else m.velocity = {};
                    m.pos = position; m.changed = now;
                }
                if (now - m.changed > 100) m.velocity = {};
            }

            m.seen = now;

            float horizon = std::clamp(predictionMs, 0.f, 50.f) / 1000.f;

            position.x += m.velocity.x * horizon; position.y += m.velocity.y * horizon;

            position.z += m.velocity.z * horizon;

            ImVec2 feet, head;Vec3 top = position;top.z += 72.f;

            if (!project(position, size, feet)) continue;
            if (settings.snapLines && (settings.snapColour & IM_COL32_A_MASK)) {
                const ImVec2 start(size.x * .5f, size.y - 1.f);
                visual_enhancements::Line(draw,start,feet,IM_COL32(0,0,0,180),settings.snapStyle,3.f);
                visual_enhancements::Line(draw,start,feet,settings.snapColour,settings.snapStyle);
            }
            if (!project(top, size, head)) continue;

            const float height = feet.y - head.y;


            if (height<4 || height>size.y * 2)continue;

            if (head.x >= 0 && head.x <= size.x && feet.y >= 0 && head.y <= size.y) ++projected;

            const float half = height * .23f;

            const ImVec2 a(head.x - half, head.y);

            const ImVec2 b(head.x + half, feet.y);

            const float boxCenterX = (a.x + b.x) * 0.5f;

            // 2D box draw
            const ImU32 accent = settings.boxColour;

            if(settings.box2d) {
                visual_enhancements::Box(draw,a,b,accent,settings.boxStyle,1.f,settings.boxFill?settings.boxFillColour:0);
            }

            ImFont* labelFont = ImGui::GetFont();
            const float labelScale = std::clamp((b.y - a.y) / 100.f, 0.65f, 1.25f);
            const float labelSize = 12.f * labelScale;
            auto measureLabel = [&](const char* t) {
                return labelFont->CalcTextSizeA(labelSize, FLT_MAX, 0.0f, t);
                };
            auto centredOutlinedLabel = [&](const char* text, float centreX, float y, ImU32 colour) {
                esp_style::OutlinedLabel(draw,labelFont,labelSize,text,centreX,y,colour);
            };

            if (settings.box3d) {
                ImVec2 corners[8]; bool valid[8];
                for (int i = 0;i < 8;++i) {
                    const Vec3 corner{ position.x + (i & 1 ? 16.f : -16.f),
                                      position.y + (i & 2 ? 16.f : -16.f),
                                      position.z + (i & 4 ? 72.f : 0.f) };
                    valid[i] = project(corner, size, corners[i]);
                }
                if(settings.boxFill)esp_style::FillBox3D(draw,corners,valid,settings.boxFillColour);
                static constexpr int edges[][2] = { { 0,1 },{ 0,2 },{ 1,3 },{ 2,3 },
                    { 4,5 },{ 4,6 },{ 5,7 },{ 6,7 },{ 0,4 },{ 1,5 },{ 2,6 },{ 3,7 } };
                for (const auto& edge : edges) if (valid[edge[0]] && valid[edge[1]]) {
                    draw->AddLine(corners[edge[0]], corners[edge[1]], IM_COL32(0, 0, 0, 220), 3.f);
                    draw->AddLine(corners[edge[0]], corners[edge[1]], settings.boxColour, 1.f);
                }
            }

            if(settings.health)visual_enhancements::Health(draw,a,b,p.health,settings.healthColour,settings.barStyle,settings.barValues);
            if(settings.skeleton && attachedPid == GetCurrentProcessId()) {
                const bool useIndexedBones=attachedOffsets && attachedOffsets->build==build_compatibility::schemaLayoutBuild;
                uintptr_t boneArrayOffset=0x1c0;
                if(useIndexedBones) {
                    const auto modelState=attachedOffsets->fields.find("CSkeletonInstance::m_modelState");
                    boneArrayOffset=modelState!=attachedOffsets->fields.end() && modelState->second
                        ? modelState->second+0x80 : 0;
                }
                // Each world-space bone transform is 32 bytes.
                uintptr_t bones=0;
                Vec3 root{};
                if(boneArrayOffset && read(p.node+boneArrayOffset,bones) && bones && read(bones,root) &&
                    std::hypot(root.x-position.x, root.y-position.y, root.z-position.z) < 160.f) {
                    constexpr int links[][2]={{6,5},{5,4},{4,2},{2,0},
                        {5,8},{8,9},{9,10},{5,13},{13,14},{14,15},
                        {0,22},{22,23},{23,24},{0,25},{25,26},{26,27}};
                    struct Joint {int slot;const char* name;};
                    constexpr Joint joints[]={{0,"pelvis"},{2,"spine_0"},{4,"spine_2"},{5,"neck_0"},{6,"head"},
                        {8,"arm_upper_L"},{9,"arm_lower_L"},{10,"hand_L"},
                        {13,"arm_upper_R"},{14,"arm_lower_R"},{15,"hand_R"},
                        {22,"leg_upper_L"},{23,"leg_lower_L"},{24,"ankle_L"},
                        {25,"leg_upper_R"},{26,"leg_lower_R"},{27,"ankle_R"}};
                    int indices[28];std::fill(std::begin(indices),std::end(indices),-1);
                    for(const auto& joint:joints)
                        indices[joint.slot]=useIndexedBones?joint.slot:
                            NamedBone(p.pawn,client+build_compatibility::fixedBoneLookupOffset,joint.name);
                    Vec3 points[28]{};bool valid[28]{};
                    for(int i=0;i<28;++i) {
                        if(indices[i]<0 || !read(bones+uintptr_t(indices[i])*32,points[i])) continue;
                        const auto& q=points[i];
                        const float dx=q.x-position.x,dy=q.y-position.y,dz=q.z-position.z;
                        valid[i]=std::isfinite(dx) && std::isfinite(dy) && std::isfinite(dz) &&
                            dx*dx+dy*dy+dz*dz<160.f*160.f;
                    }
                    for(const auto& link:links) {
                        const int i=link[0],j=link[1];ImVec2 from,to;
                        if(!valid[i] || !valid[j]) continue;
                        const auto& u=points[i];const auto& v=points[j];
                        const float dx=u.x-v.x,dy=u.y-v.y,dz=u.z-v.z;
                        if(dx*dx+dy*dy+dz*dz>80.f*80.f) continue;
                        if(project(u,size,from) && project(v,size,to)) {
                            draw->AddLine(from,to,IM_COL32(0,0,0,180),3.f);
                            draw->AddLine(from,to,settings.skeletonColour,1.4f);
                        }
                    }
                }
            }
            if(settings.name)esp_style::NameTag(draw,labelFont,labelSize,UppercaseLabel(p.name).c_str(),boxCenterX,a.y+3.f*labelScale,settings.nameColour);

            // A single compact information strip below the player.
            // Each enabled item contributes one segment, never a second box.
            if (settings.playerStatus && attachedOffsets) {
                const auto scoped = attachedOffsets->Field("C_CSPlayerPawn::m_bIsScoped");
                const auto defusing = attachedOffsets->Field("C_CSPlayerPawn::m_bIsDefusing");
                std::uint8_t flag = 0;
                const char* text = nullptr;
                if (defusing && read(p.pawn + defusing, flag) && flag == 1) text = "DEFUSING";
                else if (scoped && read(p.pawn + scoped, flag) && flag == 1) text = "SCOPED";
                const auto reload = attachedOffsets->Field("C_CSWeaponBase::m_bInReload");
                uintptr_t services = 0, activeWeapon = 0;
                std::uint32_t active = 0;
                if (read(p.pawn + kWeaponServices, services) && services &&
                    read(services + kActiveWeapon, active) && active && active != 0xffffffffu) {
                    activeWeapon = resolve(entityList, active);
                    if (!text && activeWeapon && reload && read(activeWeapon + reload, flag) && flag == 1) text = "RELOADING";
                }
                if (text) draw->AddText(labelFont, 10.f * labelScale, ImVec2(b.x + 4.f * labelScale, a.y), settings.playerStatusColour, text);
            }
            float stripAnchorY = feet.y;
            if (settings.armorBar && attachedOffsets) {
                const auto armorField=attachedOffsets->fields.find("C_CSPlayerPawn::m_ArmorValue");
                const uintptr_t armorOffset=armorField==attachedOffsets->fields.end()?0:armorField->second;
                int armor = 0;
                if (settings.box2d && armorOffset && read(p.pawn + armorOffset, armor) && armor > 0 && armor <= 100) {
                    visual_enhancements::Armor(draw,a,b,armor,settings.armorColour,settings.barStyle,settings.barValues);
                    stripAnchorY = b.y + 7.f;
                }
            }
            std::string weaponText;
            if (settings.playerWeapon && entityList) {
                uintptr_t services = 0;
                std::uint32_t handle = 0;
                char weaponName[64]{};
                if (read(p.pawn + kWeaponServices, services) && services &&
                    read(services + kActiveWeapon, handle) && handle != 0xffffffffu) {
                    const uintptr_t active = resolve(entityList, handle);
                    if (active && designerName(active, weaponName) &&
                        std::strncmp(weaponName, "weapon_", 7) == 0 && weaponName[7]) {
                        weaponText = UppercaseLabel(weaponName + 7);
                        std::replace(weaponText.begin(), weaponText.end(), '_', ' ');
                    }
                }
            }

            bool hasKit = false;
            if (settings.defuseKit) {
                uintptr_t services = 0;
                std::uint8_t kit = 0;
                hasKit = read(p.pawn + kItemServices, services) && services &&
                    read(services + kHasDefuser, kit) && kit == 1;
            }

            char distanceText[32]{};
            const bool hasDistance = settings.distanceLabel && haveLocal;
            if (hasDistance)
                std::snprintf(distanceText, sizeof(distanceText), "%.0f m", distanceMetres);

            const int weaponMode = base_ui::GetWeaponLabelMode();
            const bool hasWeapon = !weaponText.empty() && weaponMode != 0;
            const int segmentCount = int(hasWeapon) + int(hasDistance) + int(hasKit);
            if (segmentCount > 0) {
                const float padX = 9.f;
                const float gap = 7.f;
                const float separatorW = 1.f;
                const float stripHeight = labelSize + 9.f * labelScale;
                const char weaponGlyph = hasWeapon && weaponMode == 2 ? csgo_icons::Glyph(weaponText) : '\0';
                const bool fontIcon = weaponGlyph && csgo_icons::font && csgo_icons::font->IsGlyphInFont(weaponGlyph);
                const char iconText[2] = {weaponGlyph, '\0'};
                const float iconSize = 18.f * labelScale;
                const float iconW = fontIcon ? csgo_icons::font->CalcTextSizeA(iconSize, FLT_MAX, 0.f, iconText).x : measureLabel(weaponText.c_str()).x;
                const float weaponW = hasWeapon ? (weaponMode == 2 ? iconW : measureLabel(weaponText.c_str()).x) : 0.f;
                const float distanceW = hasDistance ? measureLabel(distanceText).x : 0.f;
                const float kitW = hasKit ? measureLabel("KIT").x : 0.f;
                const float totalW = weaponW + distanceW + kitW +
                    (segmentCount - 1) * (2.f * gap + separatorW) + 2.f * padX;
                const float topY = std::floor(stripAnchorY + 5.f);
                const float leftX = std::floor(boxCenterX - totalW * 0.5f);
                const ImVec2 stripMin(leftX, topY);
                const ImVec2 stripMax(leftX + totalW, topY + stripHeight);
                draw->AddRectFilled(stripMin, stripMax, IM_COL32(6, 16, 37, 225), 4.f);
                draw->AddRect(stripMin, stripMax, IM_COL32(66, 101, 194, 185), 4.f);

                float cursorX = leftX + padX;
                const float textY = topY + (stripHeight - labelSize) * 0.5f;
                auto separator = [&]() {
                    cursorX += gap;
                    draw->AddLine(ImVec2(cursorX, topY + 5.f),
                        ImVec2(cursorX, topY + stripHeight - 5.f),
                        IM_COL32(109, 140, 192, 180), separatorW);
                    cursorX += separatorW + gap;
                    };
                auto textSegment = [&](const char* content, float width, ImU32 colour) {
                    centredOutlinedLabel(content, cursorX + width * 0.5f, textY, colour);
                    cursorX += width;
                    };
                bool previous = false;
                if (hasWeapon) {
                    if (weaponMode == 2 && fontIcon) {
                        ImFont* iconFont = csgo_icons::font;
                        const ImVec2 glyphSize = iconFont->CalcTextSizeA(iconSize, FLT_MAX, 0.f, iconText);
                        const ImVec2 iconPos(cursorX + (weaponW - glyphSize.x) * 0.5f,
                            topY + (stripHeight - glyphSize.y) * 0.5f);
                        draw->AddText(iconFont, iconSize, ImVec2(iconPos.x + 1.f, iconPos.y + 1.f), IM_COL32(0, 0, 0, 255), iconText);
                        draw->AddText(iconFont, iconSize, iconPos, settings.playerWeaponColour, iconText);
                        cursorX += weaponW;
                    }
                    else {
                        textSegment(weaponText.c_str(), weaponW, settings.playerWeaponColour);
                    }
                    previous = true;
                }
                if (hasDistance) {
                    if (previous) separator();
                    textSegment(distanceText, distanceW, settings.distanceColour);
                    previous = true;
                }
                if (hasKit) {
                    if (previous) separator();
                    textSegment("KIT", kitW, settings.kitColour);
                }
            }

        }
        for (auto it = motion.begin();it != motion.end();) {
            if (now - it->second.seen > 1000) it = motion.erase(it); else ++it;
        }
        // Update diagnostics string for the overlay window.
        if (status == "ESP: connected") {
            diagnostics = "Controllers: " + std::to_string(controllersFound) +
                "  Pawns: " + std::to_string(pawnsFound) +
                "  Players: " + std::to_string(players.size()) +
                "  On screen: " + std::to_string(projected) +
                "\nWorld: highest " + std::to_string(worldHighest) + ", weapon entities " + std::to_string(worldNamedWeapons) +
                ", candidates " + std::to_string(weapons.size()) + ", tags " + std::to_string(worldTags) + (worldSkip.empty() ? "" : " | last skipped: " + worldSkip);
        }
    }

    const char* Status() { return status.c_str(); }

    const char* Diagnostics() { return diagnostics.c_str(); }

    const char* TrajectoryStatus() { static std::string combined;combined=trajectoryStatus+"\n"+areaStatus;return combined.c_str(); }

    const char* TintStatus() { static std::string snapshot;std::lock_guard<std::mutex> lock(stateMutex);snapshot = tintStatus;return snapshot.c_str(); }

    float* PredictionMs() { return &predictionMs; }

    float FrameMs() { return frameMs; }

    float SampleMs() { return sampleMs; }

    void Shutdown() {
        { std::lock_guard<std::mutex> lock(stateMutex);tintWorkerStop = true; }
        tintWake.notify_one();
        if (tintWorker.joinable()) tintWorker.join();
        // Do not unload our DLL while an async OBJ parse is still running.
        if(collisionLoading.valid()) collisionLoading.wait();
        collisionLoading = {};
        ResetCollision();collisionMap.clear();
        { std::lock_guard<std::mutex> lock(stateMutex);aimGate.Reset();aimStatus="Aimbot: stopped";
#ifdef _WIN32
          ReleaseTriggerInput();
#endif
          triggerGate.Reset();triggerLocalPawn=0;triggerStatus="Triggerbot: stopped";disconnect();retryAt = 0;status = "Waiting for CS2"; }
    }
}

