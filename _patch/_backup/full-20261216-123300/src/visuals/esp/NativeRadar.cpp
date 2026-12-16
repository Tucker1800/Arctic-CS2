#include "src/visuals/esp/NativeRadar.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "src/memory/LocalMemory.hpp"
#include "src/runtime/XorStr.hpp"
#include <atomic>
#include <mutex>
#include <memory>
#include <cstdio>
#include <cstdint>
#include <cstddef>
#include <string>
#include <Windows.h>

namespace native_radar {
    namespace {

        constexpr XorArr<sizeof("client.dll"), 'a'> kClientDll{ "client.dll" };
        constexpr XorArr<sizeof("engine2.dll"), 'b'> kEngineDll{ "engine2.dll" };
        constexpr XorArr<sizeof("dwBuildNumber"), 'c'> kBuildNumber{ "dwBuildNumber" };
        constexpr XorArr<sizeof("EntitySpottedState_t::m_bSpotted"), 'd'> kSpotted{ "EntitySpottedState_t::m_bSpotted" };
        constexpr XorArr<sizeof("C_CSPlayerPawn::m_entitySpottedState"), 'e'> kSpottedStateA{ "C_CSPlayerPawn::m_entitySpottedState" };
        constexpr XorArr<sizeof("C_CSPlayerPawnBase::m_entitySpottedState"), 'f'> kSpottedStateB{ "C_CSPlayerPawnBase::m_entitySpottedState" };
        constexpr XorArr<sizeof("CCSPlayerPawnBase::m_entitySpottedState"), 'g'> kSpottedStateC{ "CCSPlayerPawnBase::m_entitySpottedState" };
        constexpr XorArr<sizeof("CCSPlayerController::m_hPlayerPawn"), 'h'> kPawnHandle{ "CCSPlayerController::m_hPlayerPawn" };
        constexpr XorArr<sizeof("C_BaseEntity::m_iHealth"), 'i'> kHealth{ "C_BaseEntity::m_iHealth" };
        constexpr XorArr<sizeof("C_BaseEntity::m_iTeamNum"), 'j'> kTeam{ "C_BaseEntity::m_iTeamNum" };
        constexpr XorArr<sizeof("C_BaseEntity::m_pGameSceneNode"), 'k'> kSceneNode{ "C_BaseEntity::m_pGameSceneNode" };
        constexpr XorArr<sizeof("C_GameSceneNode::m_bDormant"), 'l'> kDormantA{ "C_GameSceneNode::m_bDormant" };
        constexpr XorArr<sizeof("CGameSceneNode::m_bDormant"), 'm'> kDormantB{ "CGameSceneNode::m_bDormant" };
        constexpr XorArr<sizeof("dwLocalPlayerPawn"), 'n'> kLocalPawn{ "dwLocalPlayerPawn" };
        constexpr XorArr<sizeof("dwEntityList"), 'o'> kEntityList{ "dwEntityList" };

        template <class Reader>
        uintptr_t ResolveHandle(uintptr_t list, std::uint32_t handle, std::size_t stride, Reader&& reader) {
            uintptr_t chunk = 0, entity = 0;
            if (!handle || !stride) return 0;
            if (!reader(list + 0x8 * ((handle & 0x7FFF) >> 9) + 0x10, chunk) || !chunk) return 0;
            if (!reader(chunk + stride * (handle & 0x1FF), entity)) return 0;
            return entity;
        }

        std::atomic<bool> enabled{ false };
        std::atomic<bool> resetRequested{ false };
        std::shared_ptr<const runtime_offsets::Snapshot> boundSnapshot;
        std::atomic<unsigned long long> calls{ 0 };
        std::mutex mutex;
        std::string status = "Native radar: off";

        // --- tunables -------------------------------------------------------------
        constexpr int       kMaxTargets = 64;
        constexpr int       kMaxControllers = 64;
        constexpr ULONGLONG kTargetRefreshMs = 200;
        constexpr ULONGLONG kStatusIntervalMs = 250;
        constexpr ULONGLONG kModuleCheckMs = 1000;
        constexpr std::size_t kDefaultStride = 0;
        // -------------------------------------------------------------------------

        std::uint8_t writeBuffer = 1;

        struct Resolved {
            uintptr_t client{};
            uintptr_t engine{};
            uintptr_t spotted{};
            uintptr_t pawnHandle{};
            uintptr_t health{};
            uintptr_t team{};
            uintptr_t scene{};
            uintptr_t dormant{};
            uintptr_t localPawnGlobal{};
            uintptr_t entityListGlobal{};
            uintptr_t buildGlobal{};
            std::size_t stride{ kDefaultStride };   // 0 = not detected yet
            int build{};

            bool Valid() const {
                return client && engine && spotted && pawnHandle && health && team &&
                    scene && dormant && localPawnGlobal && entityListGlobal && buildGlobal;
            }
        };

        struct Sample {
            int targets{};
            int controllers{};
            int writes{};
            std::size_t stride{ kDefaultStride };
        };

        Resolved resolved;
        uintptr_t targets[kMaxTargets]{};
        uintptr_t targetControllers[kMaxTargets]{};
        std::uint32_t targetHandles[kMaxTargets]{};
        int targetCount = 0;
        ULONGLONG nextRefresh = 0;
        ULONGLONG nextStatus = 0;
        ULONGLONG nextModuleCheck = 0;
        uintptr_t cachedClient = 0;
        uintptr_t cachedEngine = 0;
        Sample lastSample;

        template <class T>
        bool read(uintptr_t address, T& value) {
            return address && local_memory::Read(address, &value, sizeof(value));
        }

        inline bool writeFlag(uintptr_t address) {
            return address && local_memory::Write(address, &writeBuffer, 1);
        }

        // Resolve a handle to an entity through the chunked entity list.
        template <class Reader>
        uintptr_t Resolve(uintptr_t list, std::uint32_t handle, std::size_t stride, Reader&& reader) {
            uintptr_t chunk = 0, entity = 0;
            if (!handle || !stride) return 0;
            if (!reader(list + 0x8 * ((handle & 0x7FFF) >> 9) + 0x10, chunk) || !chunk) return 0;
            if (!reader(chunk + stride * (handle & 0x1FF), entity)) return 0;
            return entity;
        }

        // Detect the live chunk stride by finding the controller that owns the local pawn.
        // Indices stay below 512, so the chunk base is constant and hoisted.
        template <class Reader>
        std::size_t FindStride(uintptr_t list, uintptr_t local, uintptr_t pawnHandle, Reader&& reader) {
            static constexpr std::size_t candidates[] = { 0x70, 0x78, 0x68, 0x80 };

            uintptr_t chunk = 0;
            if (!reader(list + 0x10, chunk) || !chunk) return 0;

            for (const auto stride : candidates) {
                for (int i = 1; i <= kMaxControllers; ++i) {
                    uintptr_t controller = 0;
                    if (!reader(chunk + stride * (i & 0x1FF), controller) || !controller) continue;

                    std::uint32_t handle = 0;
                    if (!reader(controller + pawnHandle, handle) || !handle) continue;

                    uintptr_t chunk2 = 0, pawn = 0;
                    if (!reader(list + 0x8 * ((handle & 0x7FFF) >> 9) + 0x10, chunk2) || !chunk2) continue;
                    if (!reader(chunk2 + stride * (handle & 0x1FF), pawn)) continue;

                    if (pawn == local) return stride;
                }
            }
            return 0;
        }

        void SetStatus(std::string value) {
            std::lock_guard<std::mutex> lock(mutex);
            status = std::move(value);
        }

        void ResetCache() {
            resolved = {};
            boundSnapshot.reset();
            targetCount = 0;
            nextRefresh = 0;
            nextStatus = 0;
            nextModuleCheck = 0;
            cachedClient = 0;
            cachedEngine = 0;
            lastSample = {};
        }

        bool EnsureResolved() {
            const auto now = GetTickCount64();

            if (now >= nextModuleCheck) {
                nextModuleCheck = now + kModuleCheckMs;
                char clientName[sizeof(kClientDll.d)], engineName[sizeof(kEngineDll.d)];
                Dec(kClientDll, clientName);
                Dec(kEngineDll, engineName);
                cachedClient = reinterpret_cast<uintptr_t>(GetModuleHandleA(clientName));
                cachedEngine = reinterpret_cast<uintptr_t>(GetModuleHandleA(engineName));
            }
            if (!cachedClient || !cachedEngine) return false;

            const auto snapshot = runtime_offsets::Current();
            if (!snapshot || snapshot->client != cachedClient || snapshot->engine != cachedEngine)
                return false;

            char buildName[sizeof(kBuildNumber.d)]; Dec(kBuildNumber, buildName);
            const auto buildIt = snapshot->globals.find(buildName);
            if (buildIt == snapshot->globals.end()) return false;

            int build = 0;
            if (!read(cachedEngine + buildIt->second, build)) return false;

            if (boundSnapshot == snapshot && resolved.Valid() && resolved.build == build)
                return true;

            resolved = {};

            char spottedName[sizeof(kSpotted.d)]; Dec(kSpotted, spottedName);
            const auto spotted = snapshot->fields.find(spottedName);
            if (spotted == snapshot->fields.end()) return false;

            char baseA[sizeof(kSpottedStateA.d)], baseB[sizeof(kSpottedStateB.d)], baseC[sizeof(kSpottedStateC.d)];
            Dec(kSpottedStateA, baseA);
            Dec(kSpottedStateB, baseB);
            Dec(kSpottedStateC, baseC);

            uintptr_t base = 0;
            for (const char* name : { baseA, baseB, baseC }) {
                if ((base = snapshot->OptionalField(name))) break;
            }
            if (!base) return false;

            char handleName[sizeof(kPawnHandle.d)], healthName[sizeof(kHealth.d)], teamName[sizeof(kTeam.d)];
            char sceneName[sizeof(kSceneNode.d)], dormantA[sizeof(kDormantA.d)], dormantB[sizeof(kDormantB.d)];
            Dec(kPawnHandle, handleName);
            Dec(kHealth, healthName);
            Dec(kTeam, teamName);
            Dec(kSceneNode, sceneName);
            Dec(kDormantA, dormantA);
            Dec(kDormantB, dormantB);

            const auto need = [&](const char* name) { return snapshot->OptionalField(name); };
            resolved.pawnHandle = need(handleName);
            resolved.health = need(healthName);
            resolved.team = need(teamName);
            resolved.scene = need(sceneName);
            resolved.dormant = need(dormantA);
            if (!resolved.dormant) resolved.dormant = need(dormantB);
            if (!resolved.pawnHandle || !resolved.health || !resolved.team ||
                !resolved.scene || !resolved.dormant)
                return false;

            resolved.spotted = base + spotted->second;
            char pawnName[sizeof(kLocalPawn.d)], listName[sizeof(kEntityList.d)];
            Dec(kLocalPawn, pawnName);
            Dec(kEntityList, listName);
            const auto pawn = snapshot->globals.find(pawnName);
            const auto list = snapshot->globals.find(listName);
            if (pawn == snapshot->globals.end() || list == snapshot->globals.end()) return false;
            resolved.localPawnGlobal = pawn->second;
            resolved.entityListGlobal = list->second;
            resolved.buildGlobal = buildIt->second;
            if (!resolved.spotted || !resolved.localPawnGlobal || !resolved.entityListGlobal)
                return false;

            resolved.client = cachedClient;
            resolved.engine = cachedEngine;
            resolved.build = build;
            boundSnapshot = snapshot;

            targetCount = 0;
            nextRefresh = 0;
            return true;
        }

        Sample RefreshTargets(uintptr_t list, uintptr_t local, std::uint8_t localTeam) {
            Sample sample;
            targetCount = 0;

            if (!resolved.stride)
                resolved.stride = FindStride(list, local, resolved.pawnHandle,
                    [](uintptr_t address, auto& value) { return read(address, value); });

            sample.stride = resolved.stride;
            if (!sample.stride || (localTeam != 2 && localTeam != 3)) return sample;

            // Indices stay below 512, so the chunk base is constant across the loop.
            uintptr_t chunk = 0;
            if (!read(list + 0x10, chunk) || !chunk) return sample;

            for (int i = 1; i <= kMaxControllers && targetCount < kMaxTargets; i++) {
                uintptr_t controller = 0;
                if (!read(chunk + resolved.stride * (i & 0x1FF), controller) || !controller) continue;
                sample.controllers++;

                std::uint32_t handle = 0;
                if (!read(controller + resolved.pawnHandle, handle) || !handle) continue;

                uintptr_t chunk2 = 0, pawn = 0;
                if (!read(list + 0x8 * ((handle & 0x7FFF) >> 9) + 0x10, chunk2) || !chunk2) continue;
                if (!read(chunk2 + resolved.stride * (handle & 0x1FF), pawn) || !pawn) continue;
                if (pawn == local) continue;

                std::uint8_t team = 0;
                int health = 0;
                if (!read(pawn + resolved.team, team) || (team != 2 && team != 3) || team == localTeam) continue;
                if (!read(pawn + resolved.health, health) || health <= 0 || health > 100) continue;

                uintptr_t scene = 0;
                if (!read(pawn + resolved.scene, scene) || !scene) continue;

                bool dormant = false;
                if (!read(scene + resolved.dormant, dormant) || dormant) continue;

                targets[targetCount] = pawn;
                targetControllers[targetCount] = controller;
                targetHandles[targetCount] = handle;
                ++targetCount;
                sample.targets = targetCount;
            }
            return sample;
        }

    } // namespace

    void Configure(bool on) {
        const bool was = enabled.exchange(on);
        if (!on) {
            if (was) {
                resetRequested = true;
                SetStatus("Native radar: off");
            }
            return;
        }
        if (!was) {
            resetRequested = true;
            SetStatus("Native radar: waiting for game frame callback");
        }
    }

    bool Enabled() { return enabled.load(); }

    std::string Status() {
        std::lock_guard<std::mutex> lock(mutex);
        return status;
    }

    void TickGameThread() {
        if (resetRequested.exchange(false)) ResetCache();

        const auto count = ++calls;   // counts every entry, enabled or not
        if (!Enabled()) return;

        if (!EnsureResolved()) {
            const auto now = GetTickCount64();
            if (now >= nextStatus) {
                nextStatus = now + kStatusIntervalMs;
                SetStatus("Native radar: required spotting/entity schema unresolved");
            }
            return;
        }

        uintptr_t local = 0, list = 0;
        if (!read(resolved.client + resolved.localPawnGlobal, local) || !local ||
            !read(resolved.client + resolved.entityListGlobal, list) || !list) {
            targetCount = 0;
            const auto now = GetTickCount64();
            if (now >= nextStatus) {
                nextStatus = now + kStatusIntervalMs;
                SetStatus("Native radar: waiting for local pawn/entity list");
            }
            return;
        }

        const auto now = GetTickCount64();
        if (now >= nextRefresh) {
            nextRefresh = now + kTargetRefreshMs;

            std::uint8_t localTeam = 0;
            read(local + resolved.team, localTeam);
            lastSample = RefreshTargets(list, local, localTeam);
        }

        int writes = 0;
        if (resolved.stride) {
            for (int i = 0; i < targetCount; i++) {
                std::uint32_t handle = 0;
                int health = 0;
                if (read(targetControllers[i] + resolved.pawnHandle, handle) && handle == targetHandles[i] &&
                    ResolveHandle(list, handle, resolved.stride,
                        [](uintptr_t address, auto& value) { return read(address, value); }) == targets[i] &&
                    read(targets[i] + resolved.health, health) && health > 0 && health <= 100 &&
                    writeFlag(targets[i] + resolved.spotted))
                    writes++;
            }
        }
        lastSample.writes = writes;

        if (now >= nextStatus) {
            nextStatus = now + kStatusIntervalMs;

            static ULONGLONG lastAt = 0;
            static unsigned long long lastCount = 0;
            const auto dt = now - lastAt;
            const auto dc = count - lastCount;
            lastAt = now;
            lastCount = count;

            char buffer[176];
            std::snprintf(buffer, sizeof buffer,
                "Native radar: %d/%d targets written | controllers %d | stride %zu | build %d | cb/s %llu",
                lastSample.writes, lastSample.targets, lastSample.controllers,
                lastSample.stride, resolved.build, dt ? dc * 1000 / dt : 0);
            SetStatus(buffer);
        }
    }

} // namespace native_radar