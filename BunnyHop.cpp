#include "BunnyHop.hpp"
#include "BunnyHopTick.hpp"
#include "LocalMemory.hpp"
#include "MiscOffsets.hpp"
#include "RuntimeOffsets.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <atomic>
#include <mutex>

namespace bunny_hop {
namespace {
using CreateMove = void(__fastcall*)(uintptr_t, unsigned, uintptr_t);
CreateMove original = nullptr;
void* hookAddress = nullptr;
bool installed = false; // Only the DLL worker installs/disables this hook.
std::atomic<bool> requested{false}, menuOpen{true}, stopping{false};
std::atomic<HWND> gameWindow{nullptr};
std::atomic<unsigned long long> calls{0}, presses{0};
std::mutex stateMutex, statusMutex;
std::string status = "Bhop: off";
TickGate gate;
std::shared_ptr<const runtime_offsets::Snapshot> sampledOffsets, ownedOffsets;
std::uint32_t lastWritten = 0;
bool ownsButton = false;
constexpr std::uint32_t press = 0x10001, release = 0x100;

void SetStatus(std::string text) { std::lock_guard<std::mutex> lock(statusMutex); status = std::move(text); }
template<class T> bool Read(uintptr_t address, T& value) { return local_memory::Read(address, &value, sizeof(value)); }
bool CurrentModules(const runtime_offsets::Snapshot& offsets) {
    return offsets.client == reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll")) &&
        offsets.engine == reinterpret_cast<uintptr_t>(GetModuleHandleW(L"engine2.dll")) &&
        offsets.schema == reinterpret_cast<uintptr_t>(GetModuleHandleW(L"schemasystem.dll"));
}
bool Supported(const runtime_offsets::Snapshot& offsets) {
    int build = 0;
    return offsets.bhopReady && offsets.build == misc_offsets::expectedBuild && CurrentModules(offsets) &&
        Read(offsets.engine + offsets.Global("dwBuildNumber"), build) && build == misc_offsets::expectedBuild;
}
// Only undo a value we still own, on the same supported client module.
bool ReleaseOwned() {
    if (ownsButton && ownedOffsets && Supported(*ownedOffsets)) {
        std::uint32_t value = 0;
        const auto address = ownedOffsets->client + misc_offsets::jumpButton;
        if (!Read(address, value)) return false;
        if (value == lastWritten && value != release && !local_memory::Write(address, &release, sizeof(release))) return false;
    }
    ownsButton = false; ownedOffsets.reset();
    return true;
}
bool Reset() { const bool released=ReleaseOwned();gate.Reset();sampledOffsets.reset();return released; }

void __fastcall OnCreateMove(uintptr_t self, unsigned slot, uintptr_t command) {
    // Preserve the game's function and arguments exactly; only slot 0 is handled.
    original(self, slot, command);
    if (slot != 0) return;
    ++calls;
    std::lock_guard<std::mutex> lock(stateMutex);
    const auto window = gameWindow.load();
    if (stopping.load() || !requested.load() || menuOpen.load() || !window ||
        GetForegroundWindow() != window || !(GetAsyncKeyState(VK_SPACE) & 0x8000)) {
        Reset(); return;
    }
    const auto offsets = runtime_offsets::Current();
    if (!offsets || !Supported(*offsets) ||
        reinterpret_cast<uintptr_t>(hookAddress) != offsets->client + offsets->Global("dwCreateMove")) {
        Reset(); return;
    }
    if (sampledOffsets != offsets) { if(!Reset())return;sampledOffsets = offsets; }
    uintptr_t pawn = 0, clock = 0;
    int health = 0, tick = -1;
    std::uint32_t flags = 0;
    std::uint8_t moveType = 0;
    if (!Read(offsets->client + offsets->Global("dwLocalPlayerPawn"), pawn) || !pawn ||
        !Read(pawn + offsets->Field("C_BaseEntity::m_iHealth"), health) || health <= 0 || health > 100 ||
        !Read(pawn + offsets->Field("C_BaseEntity::m_fFlags"), flags) ||
        !Read(pawn + offsets->Field("C_BaseEntity::m_MoveType"), moveType) || moveType != 2 ||
        !Read(offsets->engine + offsets->Global("dwNetworkGameClient"), clock) || !clock ||
        !Read(clock + offsets->Global("dwNetworkGameClient_clientTickCount"), tick) || tick < 0) {
        Reset(); return;
    }
    const auto action = gate.Sample(pawn, clock, tick, (flags & 1u) != 0);
    if (action == Action::None) return;
    const std::uint32_t value = action == Action::Press ? press : release;
    const auto address = offsets->client + misc_offsets::jumpButton;
    std::uint32_t current = 0;
    // Unexpected button encodings invalidate this sample instead of overwriting
    // an arbitrary word if a supposedly compatible layout has changed.
    if (!Read(address, current) || (current != 0 && current != 1 && current != 0x10000 && current != press && current != release)) {
        Reset(); return;
    }
    if (local_memory::Write(address, &value, sizeof(value))) {
        ownsButton = true; ownedOffsets = offsets; lastWritten = value;
        if (action == Action::Press) ++presses;
    } else Reset();
}
}

void SetContext(HWND window, bool enabled, bool open) {
    std::lock_guard<std::mutex> lock(stateMutex);
    gameWindow = window; requested = enabled; menuOpen = open;
    if (!enabled || open || !window) {
        Reset();
    }
}
void Maintain() {
    if (stopping.load()) return;
    if (!requested.load()) { SetStatus("Bhop: off"); return; }
    if (menuOpen.load() || !gameWindow.load() || GetForegroundWindow() != gameWindow.load()) {
        std::lock_guard<std::mutex> lock(stateMutex);
        Reset(); SetStatus("Bhop: paused for menu/focus"); return;
    }
    const auto offsets = runtime_offsets::Current();
    if (!offsets || !Supported(*offsets)) {
        SetStatus("Bhop: waiting for build-14194 movement signatures/schema"); return;
    }
    const auto address = reinterpret_cast<void*>(offsets->client + offsets->Global("dwCreateMove"));
    if (installed) {
        SetStatus(address == hookAddress ? "Bhop: hook ready | hold Space" : "Bhop: CreateMove changed; restart required");
        return;
    }
    MEMORY_BASIC_INFORMATION memory{};
    if (!VirtualQuery(address, &memory, sizeof(memory)) || memory.State != MEM_COMMIT ||
        (memory.Protect & (PAGE_GUARD | PAGE_NOACCESS)) ||
        !(memory.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) {
        SetStatus("Bhop: CreateMove is not executable"); return;
    }
    hookAddress = address;
    if (MH_CreateHook(address, reinterpret_cast<void*>(OnCreateMove), reinterpret_cast<void**>(&original)) != MH_OK) {
        SetStatus("Bhop: CreateMove hook creation failed"); return;
    }
    if (MH_EnableHook(address) != MH_OK) {
        MH_RemoveHook(address); SetStatus("Bhop: CreateMove hook enable failed"); return;
    }
    installed = true;
    SetStatus("Bhop: hook ready | hold Space");
}
bool Stop() {
    stopping = true; requested = false;
    const auto result = installed ? MH_DisableHook(hookAddress) : MH_OK;
    std::lock_guard<std::mutex> lock(stateMutex);
    const bool released=Reset();
    // The host's WaitForModuleCallbacks precedes MH_Uninitialize, keeping the
    // trampoline alive until callbacks already inside this DLL have drained.
    return released && (result == MH_OK || result == MH_ERROR_DISABLED);
}
std::string Status() {
    std::lock_guard<std::mutex> lock(statusMutex);
    return status + " | calls " + std::to_string(calls.load()) + " | jump presses " + std::to_string(presses.load());
}
}
