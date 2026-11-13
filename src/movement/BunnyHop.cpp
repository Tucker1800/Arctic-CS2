#include "src/movement/BunnyHop.hpp"
#include "src/runtime/DiagnosticMode.hpp"
#include "src/movement/BunnyHopTick.hpp"
#include "src/movement/Movement_Policy.hpp"
#include "src/memory/LocalMemory.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <intrin.h>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>

namespace bunny_hop {
namespace {
using CreateMove = void(__fastcall*)(uintptr_t, unsigned, uintptr_t);
CreateMove original = nullptr;
void* hookAddress = nullptr;
bool installed = false; // Only the DLL worker installs/disables this hook.
std::atomic<bool> requested{false}, menuOpen{true}, stopping{false};
std::atomic<HWND> gameWindow{nullptr};
std::atomic<bool> airStrafeRequested{false};
std::atomic<unsigned long long> strafeWrites{0};
using CurrentCreateMove = void(__fastcall*)(uintptr_t, unsigned, bool);
using GatherMovement = void(__fastcall*)(uintptr_t, unsigned);
CurrentCreateMove originalCurrentMove = nullptr;
GatherMovement originalGatherMovement = nullptr;
void* strafeMoveAddress = nullptr;
void* strafeGatherAddress = nullptr;
bool strafeInstalled = false;

constexpr uintptr_t currentMoveRva = 0xb5af90;
constexpr uintptr_t gatherMovementRva = 0xb558a0;
// CreateMove reads two adjacent floats from its slot-zero input after gathering.
constexpr uintptr_t inputAxesOffset = 0x228 + 0x48;

struct StrafeFrame {
    uintptr_t input;
    movement_policy::Vec2 original{}, applied{};
    bool written = false;
};
thread_local StrafeFrame* activeStrafeFrame = nullptr;
std::atomic<unsigned long long> calls{0}, presses{0};
std::mutex stateMutex, statusMutex;
std::string status = "Bhop: off";
TickGate gate;
std::shared_ptr<const runtime_offsets::Snapshot> sampledOffsets, ownedOffsets;
// Jump bits inside the button word. Every other bit belongs to another input
// and has to survive our writes untouched. Harmless if jumpButton turns out to
// be a dedicated word, required if it aliases the shared m_nButtons.
constexpr std::uint32_t jumpHeld = 0x10000, jumpPressed = 0x1, jumpReleased = 0x100;
constexpr std::uint32_t jumpMask = jumpHeld | jumpPressed | jumpReleased;
std::uint32_t lastWritten = 0;
bool ownsButton = false;

void SetStatus(std::string text) { std::lock_guard<std::mutex> lock(statusMutex); status = std::move(text); }
template<class T> bool Read(uintptr_t address, T& value) { return local_memory::Read(address, &value, sizeof(value)); }
bool CurrentModules(const runtime_offsets::Snapshot& offsets) {
    return offsets.client == reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll")) &&
        offsets.engine == reinterpret_cast<uintptr_t>(GetModuleHandleW(L"engine2.dll")) &&
        offsets.schema == reinterpret_cast<uintptr_t>(GetModuleHandleW(L"schemasystem.dll"));
}
bool Supported(const runtime_offsets::Snapshot& offsets) {
    int build = 0;
    return offsets.bhopReady && build_compatibility::SupportsMovementLayout(offsets.build) &&
        CurrentModules(offsets) &&
        Read(offsets.engine + offsets.Global("dwBuildNumber"), build) && build == offsets.build;
}
uintptr_t JumpAddress(const runtime_offsets::Snapshot& offsets) {
    return offsets.client+(offsets.build==build_compatibility::updatedFrameStageBuild
        ? offsets.Global("dwJumpButton") : build_compatibility::jumpButtonOffset);
}
// Only undo a value we still own, on the same supported client module.
bool ReleaseOwned() {
    if (ownsButton && ownedOffsets && Supported(*ownedOffsets)) {
        std::uint32_t value = 0;
        const auto address = JumpAddress(*ownedOffsets);
        if (!Read(address, value)) return false;
        if ((value & jumpMask) == lastWritten) {
            const std::uint32_t cleared = (value & ~jumpMask) | (build_compatibility::UsesFrameMovement(ownedOffsets->build) ? jumpReleased : 0);
            if (!local_memory::Write(address, &cleared, sizeof(cleared))) return false;
        }
    }
    ownsButton = false; ownedOffsets.reset(); lastWritten = 0;
    return true;
}
bool Reset() { const bool released = ReleaseOwned(); gate.Reset(); sampledOffsets.reset(); return released; }

void WriteJump(const std::shared_ptr<const runtime_offsets::Snapshot>& offsets, Action action) {
    const auto address = JumpAddress(*offsets);
    std::uint32_t current = 0;
    if (!Read(address, current)) { Reset(); return; }
    // Read-modify-write so movement, attack and duck bits are preserved. The
    // per-tick pressed/released flags are rebuilt rather than accumulated, so a
    // stale flag from the game cannot leak into our sample.
    const std::uint32_t value = action == Action::Press
        ? ((current & ~jumpMask) | jumpHeld | jumpPressed)
        : ((current & ~jumpMask) | jumpReleased);
    ownsButton = true; ownedOffsets = offsets; lastWritten = value & jumpMask;
    if (value == current) return;
    if (!local_memory::Write(address, &value, sizeof(value))) { Reset(); return; }
    if (action == Action::Press) ++presses;
}

void __fastcall OnGatherMovement(uintptr_t input, unsigned slot) {
    originalGatherMovement(input, slot);
    auto* frame = activeStrafeFrame;
    if (!frame || frame->written || frame->input != input || slot != 0) return;

    const auto offsets = runtime_offsets::Current();
    if (!offsets || !CurrentModules(*offsets) ||
        reinterpret_cast<uintptr_t>(_ReturnAddress()) != offsets->client + 0xb5b27c) return;
    if (!offsets->globals.count("dwLocalPlayerPawn") || !offsets->globals.count("dwViewAngles")) return;
    const auto pawnOffset = offsets->Global("dwLocalPlayerPawn");
    const auto velocityOffset = offsets->OptionalField("C_BaseEntity::m_vecAbsVelocity");
    const auto flagsOffset = offsets->OptionalField("C_BaseEntity::m_fFlags");
    const auto healthOffset = offsets->OptionalField("C_BaseEntity::m_iHealth");
    const auto moveTypeOffset = offsets->OptionalField("C_BaseEntity::m_MoveType");
    const auto viewOffset = offsets->Global("dwViewAngles");
    if (!pawnOffset || !velocityOffset || !flagsOffset || !healthOffset || !moveTypeOffset || !viewOffset) return;

    uintptr_t pawn = 0;
    std::uint32_t flags = 0;
    std::uint8_t moveType = 0;
    int health = 0;
    movement_policy::Vec3 view{}, velocity{};
    if (!Read(offsets->client + pawnOffset, pawn) || !pawn ||
        !Read(pawn + healthOffset, health) || health <= 0 || health > 100 ||
        !Read(pawn + flagsOffset, flags) || (flags & 1u) ||
        !Read(pawn + moveTypeOffset, moveType) || moveType != 2 ||
        !Read(pawn + velocityOffset, velocity) || !Read(offsets->client + viewOffset, view) ||
        !Read(input + inputAxesOffset, frame->original)) return;

    // Slot zero is the local command. The planner only needs sequence parity here.
    static thread_local int parity = 1;
    static thread_local movement_policy::DirectionState directions;
    parity = 3 - parity;
    movement_policy::Input sample;
    sample.valid = true;
    sample.commandNumber = parity;
    sample.velocity = velocity;
    sample.viewPitch = view.x;
    sample.viewYaw = view.y;
    sample.forward = frame->original.x;
    sample.left = frame->original.y;
    // The server convars are not exposed by this adapter. Use stock air
    // settings when the native movement service supplies a valid max speed.
    const auto movementOffset=offsets->OptionalField("C_BasePlayerPawn::m_pMovementServices");
    const auto speedOffset=offsets->OptionalField("CPlayer_MovementServices::m_flMaxspeed");
    uintptr_t services=0;
    if(movementOffset && speedOffset && Read(pawn+movementOffset,services) && services &&
       Read(services+speedOffset,sample.maxSpeed)) {
        sample.airValid = true;
        sample.airAccelerate=12.f;
        sample.airMaxWishspeed=30.f;
        sample.surfaceFriction=1.f;
    }
    sample.buttons = movement_policy::Jump;
    if (sample.forward > 0.f) sample.buttons |= movement_policy::Forward;
    if (sample.forward < 0.f) sample.buttons |= movement_policy::Back;
    if (sample.left > 0.f) sample.buttons |= movement_policy::MoveLeft;
    if (sample.left < 0.f) sample.buttons |= movement_policy::MoveRight;

    movement_policy::Options options;
    options.airStrafe = true;
    options.analogOnly = true;
    const auto plan = movement_policy::Build(sample, options, directions);
    if (!plan.analog) return;

    frame->applied = *plan.analog;
    frame->written = local_memory::Write(input + inputAxesOffset, &frame->applied, sizeof(frame->applied));
    if (frame->written) ++strafeWrites;
}

void __fastcall OnCurrentMove(uintptr_t input, unsigned slot, bool active) {
    const auto window = gameWindow.load();
    if (!input || !active || slot != 0 || activeStrafeFrame || !window || menuOpen.load() || stopping.load() ||
        !airStrafeRequested.load() || runtime_diagnostics::Bypassed() || GetForegroundWindow() != window ||
        !(GetAsyncKeyState(VK_SPACE) & 0x8000) || (GetAsyncKeyState(VK_SHIFT) & 0x8000) ||
        (GetAsyncKeyState(VK_LBUTTON) & 0x8000)) {
        originalCurrentMove(input, slot, active);
        return;
    }
    StrafeFrame frame{input};
    activeStrafeFrame = &frame;
    originalCurrentMove(input, slot, active);
    activeStrafeFrame = nullptr;
    movement_policy::Vec2 current;
    const auto address = input + inputAxesOffset;
    if (frame.written && Read(address, current) &&
        current.x == frame.applied.x && current.y == frame.applied.y)
        local_memory::Write(address, &frame.original, sizeof(frame.original));
}

void MaintainStrafe() {
    if (strafeInstalled || !airStrafeRequested.load() || stopping.load()) return;
    const auto client = reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll"));
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    if (!client || !Read(client, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        dos.e_lfanew <= 0 || dos.e_lfanew > 4096 || !Read(client + dos.e_lfanew, nt) ||
        nt.Signature != IMAGE_NT_SIGNATURE || nt.FileHeader.TimeDateStamp != 0x6af4a59c ||
        nt.OptionalHeader.SizeOfImage != 0x298a000) return;

    constexpr std::uint64_t movePrefix = 0x000012cc850fd285ull;
    constexpr std::uint64_t gatherPrefix = 0x08244c8910245489ull;
    std::uint64_t move = 0, gather = 0;
    if (!Read(client + currentMoveRva, move) || move != movePrefix ||
        !Read(client + gatherMovementRva, gather) || gather != gatherPrefix) return;
    auto* moveHook = reinterpret_cast<void*>(client + currentMoveRva);
    auto* gatherHook = reinterpret_cast<void*>(client + gatherMovementRva);
    if (MH_CreateHook(gatherHook, reinterpret_cast<void*>(OnGatherMovement),
        reinterpret_cast<void**>(&originalGatherMovement)) != MH_OK) return;
    if (MH_CreateHook(moveHook, reinterpret_cast<void*>(OnCurrentMove),
        reinterpret_cast<void**>(&originalCurrentMove)) != MH_OK) {
        MH_RemoveHook(gatherHook);
        return;
    }
    if (MH_EnableHook(gatherHook) != MH_OK) {
        MH_RemoveHook(moveHook);
        MH_RemoveHook(gatherHook);
        return;
    }
    strafeGatherAddress = gatherHook;
    strafeMoveAddress = moveHook;
    strafeInstalled = true;
    // Retain any enabled trampoline until the runtime's callback drain on stop.
    if (MH_EnableHook(moveHook) != MH_OK) MH_DisableHook(gatherHook);
}

void __fastcall OnCreateMove(uintptr_t self, unsigned slot, uintptr_t command) {
    // Preserve the game's function and arguments exactly; only slot 0 is handled.
    original(self, slot, command);
    if(runtime_diagnostics::Bypassed())return;
    if (slot != 0 || !command) return;
    ++calls;
    std::lock_guard<std::mutex> lock(stateMutex);
    const auto window = gameWindow.load();
    if (stopping.load() || !requested.load() || menuOpen.load() || !window ||
        GetForegroundWindow() != window || !(GetAsyncKeyState(VK_SPACE) & 0x8000)) {
        Reset(); return;
    }
    const auto offsets = runtime_offsets::Current();
    if (!offsets || offsets->build != build_compatibility::fixedLayoutBuild || !Supported(*offsets) ||
        reinterpret_cast<uintptr_t>(hookAddress) != offsets->client + offsets->Global("dwCreateMove")) {
        Reset(); return;
    }
    if (sampledOffsets != offsets) { if (!Reset()) return; sampledOffsets = offsets; }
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
    const auto action = gate.Sample(pawn, clock, command, tick, (flags & 1u) != 0);
    if (action == Action::None) return;
    WriteJump(offsets, action);
}
}

void SetContext(HWND window, bool enabled, bool open, bool airStrafe) {
    airStrafeRequested = airStrafe;
    std::lock_guard<std::mutex> lock(stateMutex);
    gameWindow = window; requested = enabled; menuOpen = open;
    if (!enabled || open || !window || stopping.load()) { Reset(); return; }
    const auto offsets = runtime_offsets::Current();
    if (!offsets) { Reset(); return; }
    if (!build_compatibility::UsesFrameMovement(offsets->build)) return;
    // This build uses the reference's frame-based input path.
    if (GetForegroundWindow() != window || !(GetAsyncKeyState(VK_SPACE) & 0x8000) ||
        !Supported(*offsets)) { Reset(); return; }
    if (sampledOffsets != offsets) { if (!Reset()) return; sampledOffsets = offsets; }
    uintptr_t pawn = 0;
    int health = 0;
    std::uint32_t flags = 0;
    std::uint8_t moveType = 0;
    if (!Read(offsets->client + offsets->Global("dwLocalPlayerPawn"), pawn) || !pawn ||
        !Read(pawn + offsets->Field("C_BaseEntity::m_iHealth"), health) || health <= 0 || health > 100 ||
        !Read(pawn + offsets->Field("C_BaseEntity::m_fFlags"), flags) ||
        !Read(pawn + offsets->Field("C_BaseEntity::m_MoveType"), moveType) || moveType != 2) {
        Reset(); return;
    }
    ++calls;
    WriteJump(offsets, (flags & 1u) ? Action::Press : Action::Release);
}
void Maintain() {
    MaintainStrafe();
    if (stopping.load()) return;
    if (!requested.load()) { SetStatus("Bhop: off"); return; }
    if (menuOpen.load() || !gameWindow.load() || GetForegroundWindow() != gameWindow.load()) {
        std::lock_guard<std::mutex> lock(stateMutex);
        Reset(); SetStatus("Bhop: paused for menu/focus"); return;
    }
    const auto offsets = runtime_offsets::Current();
    if (!offsets || !Supported(*offsets)) {
        SetStatus("Bhop: waiting for supported movement offsets"); return;
    }
    if (build_compatibility::UsesFrameMovement(offsets->build)) { SetStatus("Bhop: frame input ready | hold Space"); return; }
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
        hookAddress = nullptr; SetStatus("Bhop: CreateMove hook creation failed"); return;
    }
    if (MH_EnableHook(address) != MH_OK) {
        MH_RemoveHook(address); hookAddress = nullptr; original = nullptr;
        SetStatus("Bhop: CreateMove hook enable failed"); return;
    }
    installed = true;
    SetStatus("Bhop: hook ready | hold Space");
}
bool Stop() {
    stopping = true; requested = false; airStrafeRequested = false;
    const auto strafeMoveDisabled = strafeInstalled ? MH_DisableHook(strafeMoveAddress) : MH_OK;
    const auto strafeGatherDisabled = strafeInstalled ? MH_DisableHook(strafeGatherAddress) : MH_OK;
    const auto disabled = installed ? MH_DisableHook(hookAddress) : MH_OK;
    std::lock_guard<std::mutex> lock(stateMutex);
    const bool released = Reset();
    // A disabled detour can still be in flight or about to call original.
    // Keep its forwarding pointer and trampoline until the global drain and
    // MH_Uninitialize, just like the other runtime hooks.
    // The host's WaitForModuleCallbacks precedes MH_Uninitialize, keeping the
    // trampoline alive until callbacks already inside this DLL have drained.
    return released && (disabled == MH_OK || disabled == MH_ERROR_DISABLED) &&
        (strafeMoveDisabled == MH_OK || strafeMoveDisabled == MH_ERROR_DISABLED) &&
        (strafeGatherDisabled == MH_OK || strafeGatherDisabled == MH_ERROR_DISABLED);
}
std::string Status() {
    std::lock_guard<std::mutex> lock(statusMutex);
    return status + " | calls " + std::to_string(calls.load()) + " | jump presses " + std::to_string(presses.load()) + " | air strafe writes " + std::to_string(strafeWrites.load());
}
}
