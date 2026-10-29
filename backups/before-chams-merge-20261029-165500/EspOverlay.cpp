#include "EspOverlay.hpp"
#include "base_menu.h"
#include "imgui.h"
#include "CsgoWeaponIcons.h"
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

namespace base_ui { int GetWeaponLabelMode(); }

namespace {
    // Offset snapshot for expected build 14193; validate after game updates.
    // An exact build match is required before using any offsets.

    constexpr int kExpectedBuild = 14193;

    constexpr uintptr_t kBuildNumber = 7053352;

    constexpr uintptr_t kEntityList = 41020168;

    constexpr uintptr_t kLocalPawn = 39229640;

    constexpr uintptr_t kViewMatrix = 39252432;

    constexpr uintptr_t kViewAngles = 39321608;

    constexpr uintptr_t kHealth = 844, kTeam = 999, kScene = 816;

    constexpr uintptr_t kOrigin = 200, kDormant = 259;

    constexpr uintptr_t kPawnHandle = 2348, kPlayerName = 1788;

    constexpr uintptr_t kEntityStride = 112;

    constexpr uintptr_t kHighestEntityIndex = 8480, kIdentity = 16, kDesignerName = 32, kOwner = 1312;

    constexpr uintptr_t kGlow = 3560, kGlowColour = 64, kGlowing = 81;

    constexpr uintptr_t kRenderColour = 3232;

    struct Vec3 { float x, y, z; };

    struct Player { Vec3 pos; uintptr_t node, pawn, controller; std::uint32_t pawnHandle; int health; int team; char name[128]; };

    struct WorldWeapon { uintptr_t entity, node; std::string name; int kind = 0; };

    HANDLE process = nullptr;
    HANDLE glowProcess = nullptr;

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

    std::string status = "Waiting for CS2";

    std::string diagnostics = "No game data yet";

    int controllersFound = 0, pawnsFound = 0;

    struct Motion { Vec3 pos{}, velocity{}; ULONGLONG changed = 0, seen = 0; bool initialized = false; };

    std::unordered_map<uintptr_t, Motion> motion;

    struct GlowBackup { uintptr_t controller; std::uint32_t handle, originalColour, appliedColour; std::uint8_t originalEnabled; bool wroteColour = false, wroteEnabled = false; };

    std::unordered_map<uintptr_t, GlowBackup> glowBackups;

    struct TintBackup { GlowBackup identity{}; std::uint32_t original = 0, applied = 0; bool written = false; };

    std::unordered_map<uintptr_t, TintBackup> tintBackups;

    std::string glowStatus = "Glow: off";

    std::string tintStatus = "Model tint: off";

    unsigned glowResetObservations = 0;

    std::mutex glowMutex;

    std::condition_variable glowWake;

    std::thread glowWorker;

    bool glowWorkerStop = false;

    base_ui::LiveEspSettings glowSettings{};

    ULONGLONG glowRetryAt = 0;

    float predictionMs = 0.f, frameMs = 0.f, sampleMs = 0.f;

    ULONGLONG previousFrame = 0;

    void clearGlow();

    void disconnect() {
        clearGlow();
        if (process) CloseHandle(process);
        process = nullptr;attachedPid = 0;client = engine = localNode = entityList = 0;players.clear();weapons.clear();worldPollAt = 0;localTeam = 0;
        controllersFound = pawnsFound = 0;diagnostics = "No game data yet";motion.clear();previousFrame = 0;sampleMs = 0.f;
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
        if (process) return true;
        if (now < retryAt) return false;
        retryAt = now + 3000;

        process = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid);
        if (!process) { status = "ESP: process access denied";return false; }
        attachedPid = pid;
        client = module(pid, L"client.dll");engine = module(pid, L"engine2.dll");
        int build = 0;
        if (!client || !engine || !read(engine + kBuildNumber, build)) {
            disconnect();status = "ESP: game modules unavailable";return false;
        }
        if (build != kExpectedBuild) {
            disconnect();status = "ESP: unsupported game build (offset update needed)";return false;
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

    void updateWeapons() {
        uintptr_t list = 0;
        int highest = 0;
        std::vector<WorldWeapon> next;
        if (!read(client + kEntityList, list) || !list || !read(list + kHighestEntityIndex, highest) || highest < 1 || highest>32767) {
            weapons.clear(); return;
        }
        for (int i = 65;i <= highest;++i) {
            const uintptr_t entity = resolve(list, static_cast<unsigned>(i));
            uintptr_t node = 0; char name[64]{};
            if (!entity || !designerName(entity, name) || !read(entity + kScene, node) || !node) continue;
            const bool isWeapon = std::strncmp(name, "weapon_", 7) == 0 && name[7];
            const bool chicken = std::strcmp(name, "chicken") == 0;
            const bool hostage = std::strcmp(name, "hostage_entity") == 0 || std::strcmp(name, "hostage") == 0;
            if (!isWeapon && !chicken && !hostage) continue;
            if (isWeapon) { std::uint32_t owner = 0; if (!read(entity + kOwner, owner) || owner != 0xffffffffu) continue; }
            const int kind = chicken ? 1 : hostage ? 2 : std::strcmp(name, "weapon_c4") == 0 ? 3 : 0;
            next.push_back({ entity,node,chicken ? "Chicken" : hostage ? "Hostage" : kind == 3 ? "Bomb" : name + 7,kind });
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
            clearGlow();players.clear();localNode = entityList = 0;status = "ESP: waiting for game state";diagnostics = "No valid game data";return;
        }
        for (float v : view) if (!std::isfinite(v)) { clearGlow();players.clear();status = "ESP: invalid view matrix";diagnostics = "No valid game data";return; }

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

    bool project(const Vec3& v, const ImVec2& size, ImVec2& out) {
        float w = matrix[12] * v.x + matrix[13] * v.y + matrix[14] * v.z + matrix[15];
        if (w < 0.01f || !std::isfinite(w))return false;
        float x = (matrix[0] * v.x + matrix[1] * v.y + matrix[2] * v.z + matrix[3]) / w;
        float y = (matrix[4] * v.x + matrix[5] * v.y + matrix[6] * v.z + matrix[7]) / w;
        if (!std::isfinite(x) || !std::isfinite(y) || std::abs(x) > 4 || std::abs(y) > 4)return false;
        out = ImVec2((x + 1) * size.x * .5f, (1 - y) * size.y * .5f);return true;
    }

    template<class T> bool writeGlow(uintptr_t address, const T& value) {
        SIZE_T count = 0;
        return glowProcess && WriteProcessMemory(glowProcess, reinterpret_cast<LPVOID>(address), &value, sizeof(value), &count) && count == sizeof(value);
    }

    bool samePawn(uintptr_t pawn, const GlowBackup& backup) {
        std::uint32_t handle = 0;
        return entityList && read(backup.controller + kPawnHandle, handle) && handle == backup.handle && resolve(entityList, handle) == pawn;
    }

    void restoreGlow(uintptr_t pawn, const GlowBackup& backup) {
        if (!samePawn(pawn, backup)) return;
        const uintptr_t base = pawn + kGlow;
        std::uint32_t colour = 0; std::uint8_t enabled = 0;
        if (backup.wroteEnabled && read(base + kGlowing, enabled) && enabled == 1) writeGlow(base + kGlowing, backup.originalEnabled);
        if (backup.wroteColour && read(base + kGlowColour, colour) && colour == backup.appliedColour) writeGlow(base + kGlowColour, backup.originalColour);
    }

    void clearGlow() {
        for (const auto& item : glowBackups) restoreGlow(item.first, item.second);
        glowBackups.clear();
        for (const auto& item : tintBackups) {
            std::uint32_t current = 0;
            if (item.second.written && samePawn(item.first, item.second.identity) &&
                read(item.first + kRenderColour, current) && current == item.second.applied)
                writeGlow(item.first + kRenderColour, item.second.original);
        }
        tintBackups.clear(); tintStatus = "Model tint: off";
        if (glowProcess) CloseHandle(glowProcess);
        glowProcess = nullptr; glowStatus = "Glow: off"; glowResetObservations = 0; glowRetryAt = 0;
    }
    void updateGlow(const base_ui::LiveEspSettings& settings) {
        if (!settings.experimentalGlow && !settings.experimentalTint) { if (glowProcess || !glowBackups.empty() || !tintBackups.empty()) clearGlow(); return; }

        if (!glowProcess) {
            const ULONGLONG now = GetTickCount64();
            if (now < glowRetryAt) return;
            glowRetryAt = now + 3000;
            glowProcess = OpenProcess(PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, attachedPid);
            if (!glowProcess) { glowStatus = "Glow: write access denied";tintStatus = "Model tint: write access denied";return; }
        }

        if (!settings.experimentalGlow) {
            for (const auto& item : glowBackups) restoreGlow(item.first, item.second);
            glowBackups.clear();glowStatus = "Glow: off";glowResetObservations = 0;
        }

        for (auto it = glowBackups.begin();it != glowBackups.end();) {
            const auto found = std::find_if(players.begin(), players.end(), [&](const Player& p) {
                return p.pawn == it->first && p.controller == it->second.controller && p.pawnHandle == it->second.handle &&
                    (!settings.teamCheck || p.team != localTeam);
                });
            if (found == players.end() || !samePawn(it->first, it->second)) { restoreGlow(it->first, it->second);it = glowBackups.erase(it); }
            else ++it;
        }

        bool failed = false;

        for (const Player& p : players) {
            if (!settings.experimentalGlow) break;
            if (settings.teamCheck && p.team == localTeam) continue;
            auto it = glowBackups.find(p.pawn);
            if (it == glowBackups.end()) {
                GlowBackup backup{};backup.controller = p.controller;backup.handle = p.pawnHandle;
                if (!samePawn(p.pawn, backup) || !read(p.pawn + kGlow + kGlowColour, backup.originalColour) ||
                    !read(p.pawn + kGlow + kGlowing, backup.originalEnabled)) {
                    failed = true;continue;
                }
                it = glowBackups.emplace(p.pawn, backup).first;
            }
            GlowBackup& backup = it->second;
            if (!samePawn(p.pawn, backup)) { failed = true;continue; }
            std::uint32_t currentColour = 0; std::uint8_t currentEnabled = 0;
            if (!read(p.pawn + kGlow + kGlowColour, currentColour) || !read(p.pawn + kGlow + kGlowing, currentEnabled)) { failed = true;continue; }
            if (currentColour != settings.glowColour) {
                if (writeGlow(p.pawn + kGlow + kGlowColour, settings.glowColour)) {
                    backup.appliedColour = settings.glowColour;backup.wroteColour = true;
                }
                else failed = true;
            }
            const std::uint8_t on = 1;
            if (currentEnabled != on) {
                if (backup.wroteEnabled) ++glowResetObservations;
                if (writeGlow(p.pawn + kGlow + kGlowing, on)) backup.wroteEnabled = true; else failed = true;
            }
        }

        if (settings.experimentalGlow) glowStatus = failed ? "Glow: some reads or writes failed" : glowBackups.empty() ? "Glow: ready, no players" :
            "Glow: active | observed resets: " + std::to_string(glowResetObservations);
        for (auto it = tintBackups.begin();it != tintBackups.end();) {
            const auto found = std::find_if(players.begin(), players.end(), [&](const Player& p) {
                return p.pawn == it->first && p.controller == it->second.identity.controller && p.pawnHandle == it->second.identity.handle &&
                    (!settings.teamCheck || p.team != localTeam);
                });
            if (!settings.experimentalTint || found == players.end() || !samePawn(it->first, it->second.identity)) {
                std::uint32_t current = 0;
                if (it->second.written && samePawn(it->first, it->second.identity) && read(it->first + kRenderColour, current) && current == it->second.applied)
                    writeGlow(it->first + kRenderColour, it->second.original);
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
                if (writeGlow(p.pawn + kRenderColour, settings.tintColour)) { backup.applied = settings.tintColour;backup.written = true; }
                else tintFailed = true;
            }
        }
        tintStatus = !settings.experimentalTint ? "Model tint: off" : tintFailed ? "Model tint: some reads or writes failed" :
            tintBackups.empty() ? "Model tint: ready, no players" : "Model tint: experimental writes active";
    }

    void runGlowWorker() {
        std::unique_lock<std::mutex> lock(glowMutex);
        while (!glowWorkerStop) {
            if ((glowSettings.experimentalGlow || glowSettings.experimentalTint) && process) updateGlow(glowSettings);
            glowWake.wait_for(lock, std::chrono::milliseconds((glowSettings.experimentalGlow || glowSettings.experimentalTint) ? 2 : 100), [] {return glowWorkerStop;});
        }
    }
}

namespace esp_overlay {
    void Render(HWND game) {
        const base_ui::LiveEspSettings settings = base_ui::GetLiveEspSettings();
        if (!settings.enabled) { std::lock_guard<std::mutex> lock(glowMutex);glowSettings.experimentalGlow = glowSettings.experimentalTint = false;disconnect();retryAt = 0;status = "ESP: disabled";return; }

        const ULONGLONG now = GetTickCount64();

        if (previousFrame && now >= previousFrame) frameMs = float(now - previousFrame);
        previousFrame = now;
        {
            std::lock_guard<std::mutex> lock(glowMutex);
            if (!attach(game, now)) { glowSettings.experimentalGlow = glowSettings.experimentalTint = false;return; }
            if (now >= pollAt) { pollAt = now + 50;update(); }
            glowSettings = settings;
            if (!settings.experimentalGlow && !settings.experimentalTint && glowProcess) clearGlow();
            if ((settings.experimentalGlow || settings.experimentalTint) && !glowWorker.joinable()) {
                glowWorkerStop = false;
                glowWorker = std::thread(runGlowWorker);
            }
        }

        glowWake.notify_one();

        if (settings.droppedWeapons || settings.chickens || settings.hostages || settings.droppedBomb) {
            if (now >= worldPollAt) { worldPollAt = now + 250;updateWeapons(); }
        }
        else { weapons.clear();worldPollAt = 0; }

        // Refresh the camera each frame; player polling remains throttled.
        float currentView[16]{};

        if (read(client + kViewMatrix, currentView)) {
            bool valid = true;
            for (float v : currentView) if (!std::isfinite(v)) { valid = false;break; }
            if (valid) std::copy(currentView, currentView + 16, matrix);
        }

        const ImVec2 size = ImGui::GetIO().DisplaySize;

        Vec3 localPosition{};

        const bool haveLocal = read(localNode + kOrigin, localPosition) && localNode &&
            std::isfinite(localPosition.x) && std::isfinite(localPosition.y) && std::isfinite(localPosition.z);

        ImDrawList* draw = ImGui::GetBackgroundDrawList();

        int projected = 0;

        Vec3 viewAngles{};

        const bool showRadar = settings.radar && haveLocal && read(client + kViewAngles, viewAngles) && std::isfinite(viewAngles.y);

        const ImVec2 radarCenter(112.f, 112.f);

        const float radarHalf = 90.f;

        if (showRadar) {
            draw->AddRectFilled(ImVec2(22.f, 22.f), ImVec2(202.f, 202.f), IM_COL32(5, 12, 25, 190), 5.f);
            draw->AddRect(ImVec2(22.f, 22.f), ImVec2(202.f, 202.f), IM_COL32(130, 155, 190, 180), 5.f);
            draw->AddLine(ImVec2(112.f, 26.f), ImVec2(112.f, 198.f), IM_COL32(130, 155, 190, 75));
            draw->AddLine(ImVec2(26.f, 112.f), ImVec2(198.f, 112.f), IM_COL32(130, 155, 190, 75));
            draw->AddCircleFilled(radarCenter, 3.f, IM_COL32(255, 255, 255, 255));
        }
        for (const WorldWeapon& weapon : weapons) {
            std::uint32_t owner = 0; std::uint8_t dormant = 0; Vec3 pos{};

            if ((weapon.kind == 0 && !settings.droppedWeapons) || (weapon.kind == 1 && !settings.chickens) ||
                (weapon.kind == 2 && !settings.hostages) || (weapon.kind == 3 && !settings.droppedBomb)) continue;

            if (((weapon.kind == 0 || weapon.kind == 3) && (!read(weapon.entity + kOwner, owner) || owner != 0xffffffffu)) ||
                !read(weapon.node + kDormant, dormant) || dormant || !read(weapon.node + kOrigin, pos) ||
                !std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z)) continue;

            if (haveLocal && settings.maxDistance > 0.f) {
                const float dx = pos.x - localPosition.x, dy = pos.y - localPosition.y, dz = pos.z - localPosition.z;
                if (std::sqrt(dx * dx + dy * dy + dz * dz) * 0.0254f > settings.maxDistance) continue;
            }
            ImVec2 screen;

            if (!project(pos, size, screen) || screen.x<0 || screen.x>size.x || screen.y<0 || screen.y>size.y) continue;
            const ImVec2 textSize = ImGui::CalcTextSize(weapon.name.c_str());
            const ImU32 colour = weapon.kind == 1 ? settings.chickenColour : weapon.kind == 2 ? settings.hostageColour :
                weapon.kind == 3 ? settings.bombColour : settings.weaponWorldColour;
            draw->AddText(ImVec2(screen.x - textSize.x * .5f, screen.y), colour, weapon.name.c_str());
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

            if (!project(position, size, feet) || !project(top, size, head))continue;

            const float height = feet.y - head.y;


            if (height<4 || height>size.y * 2)continue;

            if (head.x >= 0 && head.x <= size.x && feet.y >= 0 && head.y <= size.y) ++projected;

            const float half = height * .23f;

            const ImVec2 a(head.x - half, head.y);

            const ImVec2 b(head.x + half, feet.y);

            const float boxCenterX = (a.x + b.x) * 0.5f;
            if (settings.snapLines) {
                draw->AddLine(ImVec2(size.x * .5f, size.y), feet, settings.snapColour, 1.f);
            }

            // 2D box draw
            const ImU32 accent = settings.boxColour;

            const float corner = std::clamp(std::min(half * 0.48f, height * 0.12f), 4.f, 13.f);

            if (settings.box2d) {
                draw->AddRectFilled(a, b, IM_COL32(5, 12, 27, 13), 0.f);
                draw->AddRect(ImVec2(a.x - 1.f, a.y - 1.f), ImVec2(b.x + 1.f, b.y + 1.f), IM_COL32(1, 5, 14, 235), 0.f, 0, 3.f);
                draw->AddRect(a, b, accent, 0.f, 0, 1.15f);


                // Four short precision corners, rather than thick full-length borders.
                for (int ix = 0;ix < 2;++ix) for (int iy = 0;iy < 2;++iy) {
                    const float x = ix ? b.x : a.x, y = iy ? b.y : a.y;
                    const float sx = ix ? -1.f : 1.f, sy = iy ? -1.f : 1.f;
                    draw->AddLine(ImVec2(x, y), ImVec2(x + sx * corner, y), IM_COL32(0, 0, 0, 255), 1.75f);
                    draw->AddLine(ImVec2(x, y), ImVec2(x, y + sy * corner), IM_COL32(0, 0, 0, 255), 1.75f);
                }
            }

            ImFont* labelFont = ImGui::GetFont();
            const float labelSize = 12.0f; // fixed size, does not scale with distance
            auto measureLabel = [&](const char* t) {
                return labelFont->CalcTextSizeA(labelSize, FLT_MAX, 0.0f, t);
                };
            auto centredOutlinedLabel = [&](const char* text, float centreX, float y, ImU32 colour) {
                const ImVec2 ts = measureLabel(text);
                const ImVec2 pos(
                    std::floor(centreX - ts.x * 0.5f),
                    std::floor(y)
                );

                const ImU32 black = IM_COL32(0, 0, 0, 255);

                draw->AddText(labelFont, labelSize, ImVec2(pos.x - 1.f, pos.y), black, text);
                draw->AddText(labelFont, labelSize, ImVec2(pos.x + 1.f, pos.y), black, text);
                draw->AddText(labelFont, labelSize, ImVec2(pos.x, pos.y - 1.f), black, text);
                draw->AddText(labelFont, labelSize, ImVec2(pos.x, pos.y + 1.f), black, text);

                draw->AddText(labelFont, labelSize, pos, colour, text);
                };

            if (settings.box3d) {
                ImVec2 corners[8]; bool valid[8];
                for (int i = 0;i < 8;++i) {
                    const Vec3 corner{ position.x + (i & 1 ? 16.f : -16.f),
                                      position.y + (i & 2 ? 16.f : -16.f),
                                      position.z + (i & 4 ? 72.f : 0.f) };
                    valid[i] = project(corner, size, corners[i]);
                }
                static constexpr int edges[][2] = { { 0,1 },{ 0,2 },{ 1,3 },{ 2,3 },
                    { 4,5 },{ 4,6 },{ 5,7 },{ 6,7 },{ 0,4 },{ 1,5 },{ 2,6 },{ 3,7 } };
                for (const auto& edge : edges) if (valid[edge[0]] && valid[edge[1]]) {
                    draw->AddLine(corners[edge[0]], corners[edge[1]], IM_COL32(0, 0, 0, 220), 3.f);
                    draw->AddLine(corners[edge[0]], corners[edge[1]], settings.boxColour, 1.f);
                }
            }

            if (settings.health) {
                const float barX = a.x - 7.f, barW = 3.f;
                const float h = height * std::clamp(p.health / 100.f, 0.f, 1.f);
                draw->AddRectFilled(ImVec2(barX - 1.f, a.y - 1.f), ImVec2(barX + barW + 1.f, b.y + 1.f), IM_COL32(1, 6, 17, 225), 1.f);
                draw->AddRectFilled(ImVec2(barX, a.y), ImVec2(barX + barW, b.y), IM_COL32(36, 48, 71, 185));
                draw->AddRectFilled(ImVec2(barX, b.y - h), ImVec2(barX + barW, b.y), settings.healthColour);
            }

            if (settings.name) {
                const ImVec2 ts = measureLabel(p.name);
                const float tagW = ts.x + 14.0f;
                const float tagH = labelSize + 7.0f;
                const ImVec2 tl(std::floor(boxCenterX - tagW * 0.5f), std::floor(a.y - tagH - 7.0f));
                draw->AddRectFilled(tl, ImVec2(tl.x + tagW, tl.y + tagH), IM_COL32(6, 16, 37, 218), 4.0f);
                draw->AddRect(tl, ImVec2(tl.x + tagW, tl.y + tagH), IM_COL32(66, 101, 194, 185), 4.0f);
                centredOutlinedLabel(p.name, boxCenterX, tl.y + 3.0f, settings.nameColour);
            }

            // A single compact information strip below the player.
            // Each enabled item contributes one segment, never a second box.
            std::string weaponText;
            if (settings.playerWeapon && entityList) {
                uintptr_t services = 0;
                std::uint32_t handle = 0;
                char weaponName[64]{};
                if (read(p.pawn + 4848, services) && services &&
                    read(services + 96, handle) && handle != 0xffffffffu) {
                    const uintptr_t active = resolve(entityList, handle);
                    if (active && designerName(active, weaponName) &&
                        std::strncmp(weaponName, "weapon_", 7) == 0 && weaponName[7]) {
                        weaponText = weaponName + 7;
                        std::replace(weaponText.begin(), weaponText.end(), '_', ' ');
                    }
                }
            }

            bool hasKit = false;
            if (settings.defuseKit) {
                uintptr_t services = 0;
                std::uint8_t kit = 0;
                hasKit = read(p.pawn + 4856, services) && services &&
                    read(services + 72, kit) && kit == 1;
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
                const float stripHeight = labelSize + 9.f;
                const char weaponGlyph = hasWeapon && weaponMode == 2 ? csgo_icons::Glyph(weaponText) : '\0';
                const bool fontIcon = weaponGlyph && csgo_icons::font;
                const float iconW = fontIcon ? 20.f : measureLabel(weaponText.c_str()).x;
                const float weaponW = hasWeapon ? (weaponMode == 2 ? iconW : measureLabel(weaponText.c_str()).x) : 0.f;
                const float distanceW = hasDistance ? measureLabel(distanceText).x : 0.f;
                const float kitW = hasKit ? measureLabel("KIT").x : 0.f;
                const float totalW = weaponW + distanceW + kitW +
                    (segmentCount - 1) * (2.f * gap + separatorW) + 2.f * padX;
                const float topY = std::floor(feet.y + 5.f);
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
                        const char iconText[2] = { weaponGlyph, '\0' };
                        ImFont* iconFont = csgo_icons::font;
                        const float iconSize = 18.f;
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
        if (status == "ESP: connected") {
            diagnostics = "Controllers: " + std::to_string(controllersFound) +
                "  Pawns: " + std::to_string(pawnsFound) +
                "  Players: " + std::to_string(players.size()) +
                "  On screen: " + std::to_string(projected);
        }
    }

    const char* Status() { return status.c_str(); }

    const char* Diagnostics() { return diagnostics.c_str(); }

    const char* GlowStatus() { static thread_local std::string snapshot;std::lock_guard<std::mutex> lock(glowMutex);snapshot = glowStatus;return snapshot.c_str(); }

    const char* TintStatus() { static thread_local std::string snapshot;std::lock_guard<std::mutex> lock(glowMutex);snapshot = tintStatus;return snapshot.c_str(); }

    float* PredictionMs() { return &predictionMs; }

    float FrameMs() { return frameMs; }

    float SampleMs() { return sampleMs; }

    void Shutdown() {
        { std::lock_guard<std::mutex> lock(glowMutex);glowWorkerStop = true; }
        glowWake.notify_one();
        if (glowWorker.joinable()) glowWorker.join();
        { std::lock_guard<std::mutex> lock(glowMutex);disconnect();retryAt = 0;status = "Waiting for CS2"; }
    }
}
