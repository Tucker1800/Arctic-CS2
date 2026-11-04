#pragma once
#include <windows.h>
#include <cstdint>
#include <deque>
#include <string>
#include <utility>
#include "src/memory/LocalMemory.hpp"
#include "src/misc/MiscOffsets.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "src/menu/Base_Menu.h"
#include "imgui.h"

namespace misc_runtime {
struct Event { std::string text; ULONGLONG expires; bool hit; };
inline std::deque<Event> events;
inline uintptr_t trackedPawn = 0, trackedServices = 0;
inline int previousHits = -1, previousHealth = -1;
inline ULONGLONG idleSince = 0;
inline LONG direction = 1;
inline std::shared_ptr<const runtime_offsets::Snapshot> trackedOffsets;

inline void Reset() {
    trackedPawn = trackedServices = 0;
    previousHits = previousHealth = -1;
    idleSince = 0;
    events.clear();
    trackedOffsets.reset();
}
inline void AddEvent(std::string text, ULONGLONG now, bool hit) {
    if(events.size() >= 6) events.pop_front();
    events.push_back({std::move(text), now + 4000, hit});
}
inline void Update(HWND gameWindow, bool menuVisible) {
    const auto settings = base_ui::GetLiveMiscSettings();
    const ULONGLONG now = GetTickCount64();
    if ((!settings.preventAfk && !settings.hitSound && !settings.logHits && !settings.logDamage) ||
        menuVisible || !gameWindow || GetForegroundWindow() != gameWindow) {
        Reset();
        return;
    }
    const auto client = reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll"));
    const auto engine = reinterpret_cast<uintptr_t>(GetModuleHandleW(L"engine2.dll"));
    auto resolved = runtime_offsets::Current();
    if (resolved && (!resolved->miscReady || resolved->client != client || resolved->engine != engine ||
        resolved->schema != reinterpret_cast<uintptr_t>(GetModuleHandleW(L"schemasystem.dll")))) resolved.reset();
    if (resolved != trackedOffsets) { Reset(); trackedOffsets = resolved; }
    const auto buildOffset = resolved ? resolved->Global("dwBuildNumber") : build_compatibility::buildNumberOffset;
    const auto pawnOffset = resolved ? resolved->Global("dwLocalPlayerPawn") : build_compatibility::localPawnOffset;
    const auto healthOffset = resolved ? resolved->Field("C_BaseEntity::m_iHealth") : misc_offsets::health;
    const auto bulletOffset = resolved ? resolved->Field("C_CSPlayerPawn::m_pBulletServices") : misc_offsets::bulletServices;
    const auto hitOffset = resolved ? resolved->Field("CCSPlayer_BulletServices::m_totalHitsOnServer") : misc_offsets::totalHitsOnServer;
    int build = 0, health = 0;
    uintptr_t pawn = 0;
    if (!client || !engine ||
        !local_memory::Read(engine + buildOffset, &build, sizeof(build)) || build != (resolved ? resolved->build : build_compatibility::fixedLayoutBuild) ||
        !local_memory::Read(client + pawnOffset, &pawn, sizeof(pawn)) || !pawn ||
        !local_memory::Read(pawn + healthOffset, &health, sizeof(health)) || health < 0 || health > 100) {
        Reset();
        return;
    }
    if (pawn != trackedPawn) {
        Reset();
        trackedPawn = pawn;
        trackedOffsets = resolved;
    }
    // Baseline on enable/respawn; never report old counter values as new hits.
    if (previousHealth > 0 && health < previousHealth && settings.logDamage)
        AddEvent("Lost " + std::to_string(previousHealth - health) + " health", now, false);
    const bool respawned = previousHealth == 0 && health > 0;
    previousHealth = health;
    if (respawned) { previousHits = -1; trackedServices = 0; }
    if (settings.hitSound || settings.logHits) {
        uintptr_t services = 0;
        int hits = -1;
        if (local_memory::Read(pawn + bulletOffset, &services, sizeof(services)) && services &&
            local_memory::Read(services + hitOffset, &hits, sizeof(hits)) && hits >= 0) {
            if (trackedServices == services && previousHits >= 0 && hits > previousHits && health > 0) {
                if (settings.hitSound) MessageBeep(MB_OK); // Asynchronous system sound, no render-thread sleep.
                if (settings.logHits) AddEvent("Server hits +" + std::to_string(hits - previousHits), now, true);
            }
            trackedServices = services;
            previousHits = hits;
        } else { trackedServices = 0; previousHits = -1; }
    } else { trackedServices = 0; previousHits = -1; }
    for (auto it = events.begin(); it != events.end();) {
        if (it->expires <= now || (it->hit ? !settings.logHits : !settings.logDamage)) it = events.erase(it);
        else ++it;
    }
    float y = 24.f;
    for (const auto& event : events) {
        ImGui::GetForegroundDrawList()->AddText(ImVec2(24.f, y), IM_COL32(220, 235, 255, 255), event.text.c_str());
        y += ImGui::GetTextLineHeightWithSpacing();
    }
    if (!settings.preventAfk || health <= 0) { idleSince = now; return; }
    LASTINPUTINFO last{sizeof(LASTINPUTINFO)};
    if (!GetLastInputInfo(&last)) { idleSince = now; return; }
    constexpr DWORD intervalMs = 30000;
    if (!idleSince) idleSince = now;
    // DWORD subtraction handles the last-input clock wrapping every 49 days.
    if (now - idleSince < intervalMs ||
        static_cast<DWORD>(now) - last.dwTime < intervalMs) return;
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dx = direction;
    input.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_MOVE_NOCOALESCE;
    if (SendInput(1, &input, sizeof(input)) == 1) direction = -direction;
    idleSince = now;
}
}
