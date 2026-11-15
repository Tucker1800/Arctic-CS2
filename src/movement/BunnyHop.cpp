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
constexpr uintptr_t inputButtonsOffset = 0x228 + 0x30;

struct StrafeFrame {
    uintptr_t input;
    movement_policy::Vec2 original{}, applied{};
    bool written = false;
    bool allowStrafe = false;
};
thread_local StrafeFrame* activeStrafeFrame = nullptr;
std::atomic<unsigned long long> calls{0}, presses{0}, releases{0};
std::mutex stateMutex, statusMutex;
std::string status = "Bhop: off";
TickGate gate;
std::shared_ptr<const runtime_offsets::Snapshot> sampledOffsets, ownedOffsets;
constexpr std::uint64_t inJump = 0x2;
constexpr uintptr_t buttonValue = 0x00;
constexpr uintptr_t buttonPressed = 0x08;
constexpr uintptr_t buttonReleased = 0x10;
struct JumpState {
    std::uint64_t value = 0;
    std::uint64_t pressed = 0;
    std::uint64_t released = 0;
};
JumpState ownedState;
uintptr_t ownedAddress = 0;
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
    return offsets.globals.contains("dwBuildNumber") && offsets.bhopReady && build_compatibility::SupportsMovementLayout(offsets.build) &&
        CurrentModules(offsets) &&
        Read(offsets.engine + offsets.Global("dwBuildNumber"), build) && build == offsets.build;
}
uintptr_t JumpAddress(const runtime_offsets::Snapshot& offsets) {
    if (!offsets.client) return 0;
    if (!build_compatibility::UsesFrameMovement(offsets.build))
        return offsets.client + build_compatibility::jumpButtonOffset;
    if (!offsets.globals.contains("dwJumpButton")) return 0;
    const auto rva = offsets.Global("dwJumpButton");
    return rva ? offsets.client + rva : 0;
}

bool ReadJumpState(uintptr_t address, bool triple, JumpState& state) {
    state = {};
    return Read(address + buttonValue, state.value) &&
        (!triple || (Read(address + buttonPressed, state.pressed) &&
            Read(address + buttonReleased, state.released)));
}

// Record each completed word so a failed later write can still be released.
bool StoreJumpState(uintptr_t address, bool triple, const JumpState& state) {
    if (!local_memory::Write(address + buttonValue, &state.value, sizeof(state.value)))
        return false;
    ownedState.value = state.value & inJump;
    ownsButton = true;
    if (!triple) return true;
    if (!local_memory::Write(address + buttonPressed, &state.pressed, sizeof(state.pressed)))
        return false;
    ownedState.pressed = state.pressed & inJump;
    if (!local_memory::Write(address + buttonReleased, &state.released, sizeof(state.released)))
        return false;
    ownedState.released = state.released & inJump;
    return true;
}

bool ReleaseOwned() {
    if (ownsButton && ownedOffsets && Supported(*ownedOffsets)) {
        const auto address = ownedAddress;
        const bool triple = build_compatibility::UsesFrameMovement(ownedOffsets->build);
        JumpState current;
        if (!address || !ReadJumpState(address, triple, current)) return false;
        const bool stillOwned = (current.value & inJump) == ownedState.value &&
            (!triple || ((current.pressed & inJump) == ownedState.pressed &&
                (current.released & inJump) == ownedState.released));
        if (stillOwned) {
            current.value &= ~inJump;
            current.pressed &= ~inJump;
            current.released |= inJump;
            if (!StoreJumpState(address, triple, current)) return false;
        }
    }
    ownsButton = false;
    ownedOffsets.reset();
    ownedAddress = 0;
    ownedState = {};
    return true;
}

bool Reset() {
    const bool released = ReleaseOwned();
    gate.Reset();
    sampledOffsets.reset();
    return released;
}

void WriteJump(const std::shared_ptr<const runtime_offsets::Snapshot>& offsets, Action action, uintptr_t inputAddress = 0) {
    if (!offsets || action == Action::None) return;
    const auto address = inputAddress ? inputAddress : JumpAddress(*offsets);
    if (!address) { Reset(); return; }
    if (ownsButton && (ownedOffsets != offsets || ownedAddress != address) && !ReleaseOwned()) return;
    const bool triple = build_compatibility::UsesFrameMovement(offsets->build);
    JumpState current;
    if (!ReadJumpState(address, triple, current)) { Reset(); return; }
    ownedOffsets = offsets;
    ownedAddress = address;
    ownedState = {current.value & inJump, current.pressed & inJump, current.released & inJump};
    if (action == Action::Press) {
        current.value |= inJump;
        current.pressed |= inJump;
        current.released &= ~inJump;
    } else {
        current.value &= ~inJump;
        current.pressed &= ~inJump;
        current.released |= inJump;
    }
    if (!StoreJumpState(address, triple, current)) { Reset(); return; }
    if (action == Action::Press) ++presses;
    else ++releases;
}

void ApplyInputJump(uintptr_t input) {
    std::lock_guard<std::mutex> lock(stateMutex);
    const auto window = gameWindow.load();
    const auto offsets = runtime_offsets::Current();
    if (!input || !window || stopping.load() || !requested.load() || menuOpen.load() ||
        runtime_diagnostics::Bypassed() || GetForegroundWindow() != window ||
        !(GetAsyncKeyState(VK_SPACE) & 0x8000) || !offsets ||
        offsets->build != build_compatibility::updatedFrameStageBuild || !Supported(*offsets)) {
        Reset();
        return;
    }
    if (!offsets->globals.contains("dwLocalPlayerPawn") ||
        !offsets->fields.contains("C_BaseEntity::m_iHealth") ||
        !offsets->fields.contains("C_BaseEntity::m_fFlags") ||
        !offsets->fields.contains("C_BaseEntity::m_MoveType")) {
        Reset();
        return;
    }
    if (sampledOffsets != offsets) {
        if (!Reset()) return;
        sampledOffsets = offsets;
    }
    uintptr_t pawn = 0;
    int health = 0;
    std::uint32_t flags = 0;
    std::uint8_t moveType = 0;
    if (!Read(offsets->client + offsets->Global("dwLocalPlayerPawn"), pawn) || !pawn ||
        !Read(pawn + offsets->Field("C_BaseEntity::m_iHealth"), health) || health <= 0 || health > 100 ||
        !Read(pawn + offsets->Field("C_BaseEntity::m_fFlags"), flags) ||
        !Read(pawn + offsets->Field("C_BaseEntity::m_MoveType"), moveType) || moveType != 2) {
        Reset();
        return;
    }
    ++calls;
    WriteJump(offsets, (flags & 1u) ? Action::Press : Action::Release, input + inputButtonsOffset);
}

void __fastcall OnGatherMovement(uintptr_t input, unsigned slot) {
    originalGatherMovement(input, slot);
    auto* frame = activeStrafeFrame;
    if (!frame || frame->written || frame->input != input || slot != 0) return;

    const auto offsets = runtime_offsets::Current();
    if (!offsets || !CurrentModules(*offsets) ||
        reinterpret_cast<uintptr_t>(_ReturnAddress()) != offsets->client + 0xb5b27c) return;
    ApplyInputJump(input);
    if (!frame->allowStrafe) return;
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
        (!airStrafeRequested.load() && !requested.load()) || runtime_diagnostics::Bypassed() ||
        GetForegroundWindow() != window || !(GetAsyncKeyState(VK_SPACE) & 0x8000)) {
        originalCurrentMove(input, slot, active);
        return;
    }
    StrafeFrame frame{input};
    frame.allowStrafe = airStrafeRequested.load() &&
        !(GetAsyncKeyState(VK_SHIFT) & 0x8000) && !(GetAsyncKeyState(VK_LBUTTON) & 0x8000);
    activeStrafeFrame = &frame;
    originalCurrentMove(input, slot, active);
    activeStrafeFrame = nullptr;
    movement_policy::Vec2 current;
    const auto address = input + inputAxesOffset;
    if (frame.written && Read(address, current) &&
        current.x == frame.applied.x && current.y == frame.applied.y)
        local_memory::Write(address, &frame.original, sizeof(frame.original));
}

void UninstallStrafe() {
    if (strafeMoveAddress) {
        MH_DisableHook(strafeMoveAddress);
        MH_RemoveHook(strafeMoveAddress);
        strafeMoveAddress = nullptr;
    }
    if (strafeGatherAddress) {
        MH_DisableHook(strafeGatherAddress);
        MH_RemoveHook(strafeGatherAddress);
        strafeGatherAddress = nullptr;
    }
    originalCurrentMove = nullptr;
    originalGatherMovement = nullptr;
    strafeInstalled = false;
}

void MaintainStrafe() {
    // Stop() retains enabled trampolines until the runtime callback drain.
    if (strafeInstalled) return;
    const auto offsets = runtime_offsets::Current();
    const bool inputBhop = requested.load() && offsets &&
        offsets->build == build_compatibility::updatedFrameStageBuild;
    if ((!airStrafeRequested.load() && !inputBhop) || stopping.load()) {
        UninstallStrafe();
        return;
    }
    const auto client = reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll"));
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    if (!client || !Read(client, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        dos.e_lfanew <= 0 || dos.e_lfanew > 4096 || !Read(client + dos.e_lfanew, nt) ||
        nt.Signature != IMAGE_NT_SIGNATURE || nt.FileHeader.TimeDateStamp != 0x6af4a59c ||
        nt.OptionalHeader.SizeOfImage != 0x298a000) {
        UninstallStrafe();
        return;
    }

    constexpr std::uint64_t movePrefix = 0x000012cc850fd285ull;
    constexpr std::uint64_t gatherPrefix = 0x244c894810245489ull; // 89 54 24 10 48 89 4C 24
    std::uint64_t move = 0, gather = 0;
    if (!Read(client + currentMoveRva, move) || move != movePrefix ||
        !Read(client + gatherMovementRva, gather) || gather != gatherPrefix) {
        UninstallStrafe();
        return;
    }
    strafeMoveAddress = reinterpret_cast<void*>(client + currentMoveRva);
    strafeGatherAddress = reinterpret_cast<void*>(client + gatherMovementRva);
    const auto gatherCreated = MH_CreateHook(strafeGatherAddress,
        reinterpret_cast<void*>(OnGatherMovement), reinterpret_cast<void**>(&originalGatherMovement));
    if (gatherCreated != MH_OK) {
        UninstallStrafe();
        return;
    }
    const auto moveCreated = MH_CreateHook(strafeMoveAddress,
        reinterpret_cast<void*>(OnCurrentMove), reinterpret_cast<void**>(&originalCurrentMove));
    if (moveCreated != MH_OK) {
        UninstallStrafe();
        return;
    }
    // Enable both detours in one MinHook thread suspension.
    if (MH_QueueEnableHook(strafeGatherAddress) != MH_OK ||
        MH_QueueEnableHook(strafeMoveAddress) != MH_OK || MH_ApplyQueued() != MH_OK) {
        UninstallStrafe();
        return;
    }
    strafeInstalled = true;
}

Action PreCreateMove(uintptr_t command) {
    if (runtime_diagnostics::Bypassed() || !command) return Action::None;
    ++calls;
    const auto window = gameWindow.load();
    if (stopping.load() || !requested.load() || menuOpen.load() || !window ||
        GetForegroundWindow() != window || !(GetAsyncKeyState(VK_SPACE) & 0x8000)) {
        Reset(); return Action::None;
    }
    const auto offsets = runtime_offsets::Current();
    if (!offsets || offsets->build != build_compatibility::fixedLayoutBuild || !Supported(*offsets) ||
        !offsets->globals.contains("dwCreateMove") ||
        reinterpret_cast<uintptr_t>(hookAddress) != offsets->client + offsets->Global("dwCreateMove")) {
        Reset(); return Action::None;
    }
    if (sampledOffsets != offsets) { if (!Reset()) return Action::None; sampledOffsets = offsets; }
    if (!offsets->globals.contains("dwLocalPlayerPawn") ||
        !offsets->globals.contains("dwNetworkGameClient") ||
        !offsets->globals.contains("dwNetworkGameClient_clientTickCount") ||
        !offsets->fields.contains("C_BaseEntity::m_iHealth") ||
        !offsets->fields.contains("C_BaseEntity::m_fFlags") ||
        !offsets->fields.contains("C_BaseEntity::m_MoveType")) {
        Reset();
        return Action::None;
    }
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
        Reset(); return Action::None;
    }
    return gate.Sample(pawn, clock, command, tick, (flags & 1u) != 0);
}

void __fastcall OnCreateMove(uintptr_t self, unsigned slot, uintptr_t command) {
    if (slot == 0) {
        std::lock_guard<std::mutex> lock(stateMutex);
        const auto action = PreCreateMove(command);
        if (action != Action::None) WriteJump(sampledOffsets, action);
    }
    original(self, slot, command);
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
    if (offsets->build == build_compatibility::updatedFrameStageBuild) return;
    // This build uses the reference's frame-based input path.
    if (GetForegroundWindow() != window || !(GetAsyncKeyState(VK_SPACE) & 0x8000) ||
        !Supported(*offsets)) { Reset(); return; }
    if (sampledOffsets != offsets) { if (!Reset()) return; sampledOffsets = offsets; }
    if (!offsets->globals.contains("dwLocalPlayerPawn") ||
        !offsets->fields.contains("C_BaseEntity::m_iHealth") ||
        !offsets->fields.contains("C_BaseEntity::m_fFlags") ||
        !offsets->fields.contains("C_BaseEntity::m_MoveType")) {
        Reset();
        return;
    }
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
    if (offsets->build == build_compatibility::updatedFrameStageBuild) {
        SetStatus(strafeInstalled ? "Bhop: input hook ready | hold Space" : "Bhop: waiting for input hook");
        return;
    }
    if (build_compatibility::UsesFrameMovement(offsets->build)) { SetStatus("Bhop: frame input ready | hold Space"); return; }
    if (!offsets->globals.contains("dwCreateMove")) {
        SetStatus("Bhop: waiting for CreateMove");
        return;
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
    return status + " | calls " + std::to_string(calls.load()) + " | press writes " + std::to_string(presses.load()) + " | release writes " + std::to_string(releases.load()) + " | air strafe writes " + std::to_string(strafeWrites.load());
}
}
