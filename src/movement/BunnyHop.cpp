extern "C" void ArcticRegisterHook(void* target, void* trampoline); // shim registry
extern "C" void ArcticRegisterHook(void* target, void* trampoline); // shim registry
#include "../rage/RageBot.hpp"
#include "src/runtime/ModuleNames.h"
#include "../rage/RageBot.hpp"
#include "src/movement/BunnyHop.hpp"
#include "../rage/RageBot.hpp"
#include "src/runtime/DiagnosticMode.hpp"
#include "../rage/RageBot.hpp"
#include "src/movement/BunnyHopTick.hpp"
#include "../rage/RageBot.hpp"
#include "src/movement/Movement_Policy.hpp"
#include "../rage/RageBot.hpp"
#include "src/movement/Strafe.hpp"
#include "../rage/RageBot.hpp"
#include "src/memory/LocalMemory.hpp"
#include "../rage/RageBot.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "../rage/RageBot.hpp"
#include "third_party/minhook/include/MinHook.h"
#include "../rage/RageBot.hpp"
#include <intrin.h>
#include "../rage/RageBot.hpp"
#include <atomic>
#include "../rage/RageBot.hpp"
#include <cmath>
#include "../rage/RageBot.hpp"
#include <memory>
#include "../rage/RageBot.hpp"
#include <mutex>
#include "../rage/RageBot.hpp"
#include <string>
#include "../rage/RageBot.hpp"
#include <windows.h>

namespace bunny_hop {
    std::atomic<bool> g_slowWalkRequested{ false };
    std::atomic<float> g_slowWalkRatio{ 0.40f };
    void SetSlowWalk(bool enabled, float ratio) {
        g_slowWalkRequested.store(enabled);
        if (ratio > 0.01f && ratio <= 1.0f) g_slowWalkRatio.store(ratio);
    }

    namespace {
        using CreateMove = void(__fastcall*)(uintptr_t, unsigned, uintptr_t);
        CreateMove original = nullptr;
        void* hookAddress = nullptr;
        bool installed = false; // Only the DLL worker installs/disables this hook.
        std::atomic<bool> requested{ false }, menuOpen{ true }, stopping{ false };
        std::atomic<HWND> gameWindow{ nullptr };
        std::atomic<bool> airStrafeRequested{ false };
        std::atomic<unsigned long long> strafeWrites{ 0 };
        std::atomic<unsigned long long> gatherCalls{ 0 }, wrongReturn{ 0 }, readFail{ 0 }, noPlan{ 0 }, noFrame{ 0 }, badView{ 0 }, unsupported{ 0 };
        // Set to true to bypass the planner and write a fixed hard right strafe.
        std::atomic<bool> strafeRawTest{ false };
        std::atomic<float> probeViewPitch{ 0.f }, probeViewYaw{ 0.f }, probeSpeed{ 0.f }, probeMaxSpeed{ 0.f }, probeTurn{ 0.f }, probeWish{ 0.f }, probeRelative{ 0.f };
        using CurrentCreateMove = void(__fastcall*)(uintptr_t, unsigned, bool);
        using GatherMovement = void(__fastcall*)(uintptr_t, unsigned);
        CurrentCreateMove originalCurrentMove = nullptr;
        GatherMovement originalGatherMovement = nullptr;
        void* strafeMoveAddress = nullptr;
        void* strafeGatherAddress = nullptr;
        bool strafeInstalled = false;

        // 0x48 is m_flForwardMove, 0x4C is m_flSideMove (left-positive).
        constexpr uintptr_t inputAxesOffset = 0x228 + 0x48;
        constexpr uintptr_t inputButtonsOffset = 0x228 + 0x30;
        // Gathered keyboard input uses normalized axes (native full input is +/-1).
        constexpr float wishSpeedScale = 1.f;
        constexpr float deg = 57.29577951308232f;
        // One write lands per tick, so the plan is built as a single slice. Left
        // at the full capacity it would simulate 32 ticks of acceleration and the
        // last wish would be measured against a velocity 32 ticks ahead.
        constexpr std::size_t planSlices = 1;

        struct StrafeFrame {
            uintptr_t input;
            movement_policy::Vec2 original{}, applied{};
            bool written = false;
            bool allowStrafe = false;
            bool report = false;
        };
        static StrafeFrame* activeStrafeFrame = nullptr;
        strafe::Controller strafeController;
        std::atomic<std::uint32_t> commandCounter{ 0 };
        std::atomic<unsigned long long> calls{ 0 }, presses{ 0 }, releases{ 0 };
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
        bool jumpWasHeld = false;

        void LogLine(std::string text);
        void SetStatus(std::string text) {
            bool changed = false;
            {
                std::lock_guard<std::mutex> lock(statusMutex);
                changed = status != text;
                if (changed) status = text;
            }
            // Record transitions once (not every worker pass) for offline
            // diagnosis when a build is missing a verified input hook.
            if (changed) LogLine(std::move(text));
        }
        template<class T> bool Read(uintptr_t address, T& value) { return local_memory::Read(address, &value, sizeof(value)); }
        uintptr_t MovementTypeField(const runtime_offsets::Snapshot& offsets) {
            const auto actual = offsets.OptionalField("C_BaseEntity::m_nActualMoveType");
            return actual ? actual : offsets.OptionalField("C_BaseEntity::m_MoveType");
        }
        bool CurrentModules(const runtime_offsets::Snapshot& offsets) {
            return offsets.client == reinterpret_cast<uintptr_t>(GetModuleHandleW(arctic::names::ClientDll())) &&
                offsets.engine == reinterpret_cast<uintptr_t>(GetModuleHandleW(L"engine2.dll")) &&
                offsets.schema == reinterpret_cast<uintptr_t>(GetModuleHandleW(L"schemasystem.dll"));
        }
        std::mutex logMutex;
        std::atomic<unsigned long long> logStamps{ 0 };

        void LogLine(std::string text) {
            std::lock_guard<std::mutex> lock(logMutex);
            wchar_t temp[MAX_PATH]{};
            if (!GetTempPathW(MAX_PATH, temp)) return;
            const std::wstring path = std::wstring(temp) + L"bhop_status.log";
            HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE) return;
            text += "\r\n";
            DWORD written = 0;
            WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
            CloseHandle(file);
        }

        bool LogDue() {
            const auto now = GetTickCount64();
            if (now - logStamps.load() < 250) return false;
            logStamps = now;
            return true;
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
            jumpWasHeld = false;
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
            ownedState = { current.value & inJump, current.pressed & inJump, current.released & inJump };
            if (action == Action::Press) {
                current.value |= inJump;
                current.pressed |= inJump;
                current.released &= ~inJump;
            }
            else {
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
            const bool jumpHeld = (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;
            if (!input || !window || stopping.load() || !requested.load() || menuOpen.load() ||
                runtime_diagnostics::Bypassed() || GetForegroundWindow() != window ||
                !jumpHeld || !offsets ||
                !build_compatibility::UsesGatherMovement(offsets->build) || !Supported(*offsets)) {
                Reset();
                return;
            }
            if (!offsets->globals.contains("dwLocalPlayerPawn") ||
                !offsets->fields.contains("C_BaseEntity::m_iHealth") ||
                !offsets->fields.contains("C_BaseEntity::m_fFlags") ||
                !MovementTypeField(*offsets)) {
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
                !Read(pawn + offsets->OptionalField("C_BaseEntity::m_iHealth"), health) || health <= 0 || health > 100 ||
                !Read(pawn + offsets->OptionalField("C_BaseEntity::m_fFlags"), flags) ||
                !Read(pawn + MovementTypeField(*offsets), moveType) || moveType != 2) {
                Reset();
                return;
            }
            ++calls;
            // Use the physical edge: the pressed mask can still contain our
            // own synthetic press from the preceding gathered command.
            const bool freshPress = jumpHeld && !jumpWasHeld;
            jumpWasHeld = jumpHeld;
            WriteJump(offsets, HeldJumpAction((flags & 1u) != 0, freshPress), input + inputButtonsOffset);
        }

        void ApplyAirStrafe(uintptr_t input, StrafeFrame* frame,
                            const decltype(runtime_offsets::Current())& offsets) {
            if (!offsets->globals.count("dwLocalPlayerPawn") || !offsets->globals.count("dwViewAngles")) return;
            const auto pawnOffset = offsets->Global("dwLocalPlayerPawn");
            const auto viewOffset = offsets->Global("dwViewAngles");
            const auto flagsOffset = offsets->OptionalField("C_BaseEntity::m_fFlags");
            const auto healthOffset = offsets->OptionalField("C_BaseEntity::m_iHealth");
            const auto moveTypeOffset = MovementTypeField(*offsets);
            const auto velocityOffset = offsets->OptionalField("C_BaseEntity::m_vecAbsVelocity");
            const auto movementOffset = offsets->OptionalField("C_BasePlayerPawn::m_pMovementServices");
            const auto speedOffset = offsets->OptionalField("CPlayer_MovementServices::m_flMaxspeed");
            const auto waterOffset = offsets->OptionalField("C_BaseEntity::m_waterLevel");
            if (!pawnOffset || !viewOffset || !flagsOffset || !healthOffset || !moveTypeOffset ||
                !velocityOffset || !movementOffset || !speedOffset) {
                ++readFail;
                return;
            }

            uintptr_t pawn = 0;
            std::uint32_t flags = 0;
            std::uint8_t moveType = 0;
            std::uint8_t waterLevel = 0;
            int health = 0;
            movement_policy::Vec3 velocity{};
            if (!Read(offsets->client + pawnOffset, pawn) || !pawn ||
                !Read(pawn + healthOffset, health) || health <= 0 || health > 100 ||
                !Read(pawn + moveTypeOffset, moveType) ||
                !Read(pawn + velocityOffset, velocity) ||
                !Read(pawn + flagsOffset, flags) ||
                (waterOffset && !Read(pawn + waterOffset, waterLevel))) {
                ++readFail;
                return;
            }
            probeSpeed = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y);
            if (flags & 1u) {
                if (LogDue()) LogLine("ground speed " + std::to_string(probeSpeed.load()));
                ++readFail;
                return;
            }

            if (strafeRawTest.load()) {
                frame->applied = { 0.f, -wishSpeedScale }; // hard right, no planner
                frame->written = local_memory::Write(input + inputAxesOffset, &frame->applied, sizeof(frame->applied));
                if (frame->written) ++strafeWrites;
                if (frame->written && LogDue())
                    LogLine("raw out " + std::to_string(frame->applied.x) + "/" + std::to_string(frame->applied.y) + " speed " + std::to_string(probeSpeed.load()));
                return;
            }

            movement_policy::Vec3 view{};
            movement_policy::Input sample{};
            movement_policy::Vec2 rawAxes{};
            uintptr_t services = 0;
            if (!Read(offsets->client + viewOffset, view) ||
                !Read(pawn + movementOffset, services) || !services ||
                !Read(services + speedOffset, sample.maxSpeed)) {
                ++readFail;
                return;
            }
            Read(input + inputAxesOffset, rawAxes);
            probeViewPitch = view.x;
            probeViewYaw = view.y;
            probeMaxSpeed = sample.maxSpeed;
            if (!std::isfinite(view.x) || !std::isfinite(view.y) ||
                view.x < -90.1f || view.x > 90.1f || view.y < -180.1f || view.y > 180.1f) {
                ++badView;
                return;
            }

            // The game only repopulates the axes when the key state changes, so after
            // the first tick of a hold they carry our own output. Read the keys instead.
            const bool keyW = (GetAsyncKeyState('W') & 0x8000) != 0;
            const bool keyS = (GetAsyncKeyState('S') & 0x8000) != 0;
            const bool keyA = (GetAsyncKeyState('A') & 0x8000) != 0;
            const bool keyD = (GetAsyncKeyState('D') & 0x8000) != 0;
            const bool keySpeed = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
            const bool jumpHeld = (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;
            if (keySpeed) return;

            // Keep explicit WASD steering; when the player holds only Space,
            // use the forward wish as a safe fallback so the planner doesn't
            // silently return "skipped" with both direction axes at zero.
            const float physicalForward = (keyW ? 1.f : 0.f) - (keyS ? 1.f : 0.f);
            const float keyLeft = (keyA ? 1.f : 0.f) - (keyD ? 1.f : 0.f);
            if (physicalForward == 0.f && keyLeft == 0.f && !jumpHeld) return;
            const float keyForward = (physicalForward == 0.f && keyLeft == 0.f) ? 1.f : physicalForward;

            strafe::Frame state{};
            state.command = ++commandCounter;
            state.readable = true;
            state.enabled = true;
            state.airborne = true;
            state.movement_allowed = true;
            state.alive = health > 0;
            state.move_type = static_cast<strafe::MoveType>(moveType);
            state.water_level = waterLevel;
            state.velocity = { velocity.x, velocity.y };
            state.command_yaw = view.y;
            state.opening_forward = keyForward;
            state.opening_left = keyLeft;
            state.forward = keyForward;
            state.left = keyLeft;
            state.air_accelerate = 12.f;
            state.speed_bound = sample.maxSpeed;
            state.air_cap = 30.f;
            state.friction = 1.f;
            state.interval = 1.f / 64.f;
            state.reserved_steps = strafe::capacity - planSlices;

            float turn = 0.f;
            const auto result = strafeController.run(state, {},
                [&](const strafe::Plan& plan) {
                    for (std::size_t i = 0; i < plan.count; ++i) turn += plan.turns[i].yaw_delta;
                    return true;
                });
            probeTurn = turn;
            if (result == strafe::Result::unsupported_state) { ++unsupported; return; }
            if (result != strafe::Result::written) { ++noPlan; return; }

            // Rotating the axes by the accumulated turn reproduces the planned wish
            // without touching the camera.
            const auto axes = strafe::movement_axes({keyForward, keyLeft}, turn, wishSpeedScale);
            const float rawMag = std::sqrt(rawAxes.x * rawAxes.x + rawAxes.y * rawAxes.y);
            const float axisScale = (rawMag > 1.f) ? rawMag : ((sample.maxSpeed > 1.f) ? sample.maxSpeed : 250.f);
            frame->applied = { axes.x * axisScale, axes.y * axisScale };
            if (!std::isfinite(frame->applied.x) || !std::isfinite(frame->applied.y)) {
                ++noPlan;
                return;
            }

            // Both the held-key direction and the written direction are
            // measured relative to the current horizontal velocity.
            const float velocityAngle = std::atan2(velocity.y, velocity.x) * deg;
            probeRelative = std::remainder(view.y + std::atan2(keyLeft, keyForward) * deg - velocityAngle, 360.f);
            probeWish = std::remainder(probeRelative.load() + turn, 360.f);

            frame->written = local_memory::Write(input + inputAxesOffset, &frame->applied, sizeof(frame->applied));
            if (frame->written) ++strafeWrites;
            frame->report = frame->written && LogDue();
            if (frame->report)
                LogLine("air keys " + std::to_string(keyW ? 1 : 0) + std::to_string(keyS ? 1 : 0)
                    + std::to_string(keyA ? 1 : 0) + std::to_string(keyD ? 1 : 0)
                    + " raw " + std::to_string(rawAxes.x) + "/" + std::to_string(rawAxes.y)
                    + " out " + std::to_string(frame->applied.x) + "/" + std::to_string(frame->applied.y)
                    + " turn " + std::to_string(turn)
                    + " wish " + std::to_string(probeWish.load())
                    + " rel " + std::to_string(probeRelative.load())
                    + " vyaw " + std::to_string(velocityAngle)
                    + " view " + std::to_string(view.x) + "/" + std::to_string(view.y)
                    + " vel " + std::to_string(velocity.x) + "/" + std::to_string(velocity.y)
                    + " speed " + std::to_string(probeSpeed.load())
                    + " ms " + std::to_string(probeMaxSpeed.load())
                    + " wl " + std::to_string(waterLevel)
                    + " rf " + std::to_string(readFail.load())
                    + " w " + std::to_string(strafeWrites.load()));
        }

        void ApplySlowWalk(uintptr_t input, const decltype(runtime_offsets::Current())& offsets) {
    float ratio = g_slowWalkRatio.load();
    if (!(ratio > 0.05f) || ratio > 1.0f) ratio = 0.40f;
    static float baseF = 0.f, baseL = 0.f;
    static float outF = 0.f, outL = 0.f;
    static bool haveOut = false, applied = false;
    movement_policy::Vec2 raw{};
    if (!local_memory::Read(input + inputAxesOffset, &raw, sizeof(raw))) return;
    const float eps = 0.05f;
    const bool ours = haveOut && std::fabs(raw.x - outF) <= eps && std::fabs(raw.y - outL) <= eps;
    if (!ours) { baseF = raw.x; baseL = raw.y; }
    const bool want = g_slowWalkRequested.load() && offsets;
    movement_policy::Vec2 full{ baseF, baseL };
    if (!want) {
        if (applied) { if (local_memory::Write(input + inputAxesOffset, &full, sizeof(full))) { outF = full.x; outL = full.y; haveOut = true; applied = false; } }
        else { haveOut = false; }
        return;
    }
    if (!offsets->globals.count("dwLocalPlayerPawn")) return;
    uintptr_t pawn = 0; int hp = 0; std::uint32_t fl = 0;
    if (!Read(offsets->client + offsets->Global("dwLocalPlayerPawn"), pawn) || !pawn) return;
    const auto ho = offsets->OptionalField("C_BaseEntity::m_iHealth");
    const auto fo = offsets->OptionalField("C_BaseEntity::m_fFlags");
    if (!ho || !fo) return;
    if (!Read(pawn + ho, hp) || hp <= 0 || hp > 100) return;
    const bool grounded = Read(pawn + fo, fl) && (fl & 1u);
    const float mag = std::sqrt(baseF * baseF + baseL * baseL);
    if (!grounded || mag < 1.0f) {
        if (applied) { if (local_memory::Write(input + inputAxesOffset, &full, sizeof(full))) { outF = full.x; outL = full.y; haveOut = true; applied = false; } }
        return;
    }
    movement_policy::Vec2 out{ baseF * ratio, baseL * ratio };
    if (!std::isfinite(out.x) || !std::isfinite(out.y)) return;
    if (local_memory::Write(input + inputAxesOffset, &out, sizeof(out))) { outF = out.x; outL = out.y; haveOut = true; applied = true; }
}
void __fastcall OnGatherMovement(uintptr_t input, unsigned slot) {
            if (!originalGatherMovement) return;
            const uintptr_t ret = reinterpret_cast<uintptr_t(__fastcall*)(uintptr_t, unsigned)>(originalGatherMovement)(input, slot);
            const auto offsets = runtime_offsets::Current();
            auto* frame = activeStrafeFrame;
            if (!frame) ++noFrame;
            const bool frameOk = frame && !frame->written && frame->input == input && slot == 0;
            const bool raOk = offsets && CurrentModules(*offsets) &&
                reinterpret_cast<uintptr_t>(_ReturnAddress()) == offsets->client +
                    (offsets->build >= build_compatibility::movementGatherBuild ? 0xb6086c :
                     offsets->build == build_compatibility::novemberUpdateBuild ? 0xb5bd1c : 0xb5b27c);
            if (!frameOk || !raOk) {
                ++wrongReturn;
                return;
            }
            ++gatherCalls;
            ApplyInputJump(input);
            ApplySlowWalk(input, offsets);
            // CurrentMove copies these axes into the command after this callback.
            if (frame->allowStrafe) ApplyAirStrafe(input, frame, offsets);

            if (frame->written && frame->report) {
                movement_policy::Vec2 gathered{};
                if (Read(input + inputAxesOffset, gathered))
                    LogLine("strafe input readback " + std::to_string(gathered.x) + "/" + std::to_string(gathered.y)
                        + " requested " + std::to_string(frame->applied.x) + "/" + std::to_string(frame->applied.y));
            }
        }

        void __fastcall OnCurrentMove(uintptr_t input, unsigned slot, bool active) {
            if (!originalCurrentMove) return;
            if (input && slot == 0) {
                static std::atomic<unsigned long long> cmLog{ 0 };
                const auto cmNow = GetTickCount64();
                if (cmNow - cmLog.load() >= 500) {
                    cmLog = cmNow;
                    float w[24]{};
                    local_memory::Read(input + 0x240, w, sizeof(w));
                    const auto o2 = runtime_offsets::Current();
                    const auto p2 = o2 ? rage::LocalPawn(*o2) : 0;
                    const auto s2 = o2 ? o2->OptionalField("C_CSPlayerPawn::m_pAimPunchServices") : 0;
                    uintptr_t sv2 = 0;
                    if (p2 && s2) Read(p2 + s2, sv2);
                    float pf2[2]{};
                    float av[3]{};
                    if (o2) { const auto v2 = o2->globals.find("dwViewAngles"); if (v2 != o2->globals.end() && v2->second) local_memory::Read(o2->client + v2->second, av, sizeof(av)); }                    if (sv2) Read(sv2 + 0x70, pf2);
                    std::string c2;
                    for (int k = 0; k < 24; k++) { c2 += std::to_string(w[k]); c2 += (k % 4 == 3) ? " | " : " "; }
                    LogLine("CM pf=" + std::to_string(pf2[0]) + "/" + std::to_string(pf2[1]) + " NS=" + std::to_string(rage::g_nrNr) + " SV=" + std::to_string(rage::g_nrSvc) + " BV=" + std::to_string(rage::g_nrB[0]) + "/" + std::to_string(rage::g_nrB[1]) + " AV=" + std::to_string(rage::g_nrA[0]) + "/" + std::to_string(rage::g_nrA[1]) + " W=" + c2);
                }
            }
            { static std::atomic<unsigned long long> stamp{ 0 }; const auto now = GetTickCount64(); if (now - stamp.load() >= 1000) { stamp = now; LogLine("curmove slot=" + std::to_string(slot) + " active=" + std::to_string(active ? 1 : 0) + " fg=" + std::to_string((int)(GetForegroundWindow() == gameWindow.load()))); } }
            const auto window = gameWindow.load();
            if (!input || !active || slot != 0 || activeStrafeFrame || !window || menuOpen.load() || stopping.load() ||
                (!airStrafeRequested.load() && !requested.load() && !g_slowWalkRequested.load()) || runtime_diagnostics::Bypassed() ||
                GetForegroundWindow() != window) {
            rage::CompensateRecoil(input);
            rage::CommandScope aaScope(input);
                originalCurrentMove(input, slot, active);
                return;
            }
            StrafeFrame frame{ input };
            frame.allowStrafe = airStrafeRequested.load();
            activeStrafeFrame = &frame;
            rage::CompensateRecoil(input);
            rage::CommandScope aaScope(input);
            originalCurrentMove(input, slot, active);
            activeStrafeFrame = nullptr;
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
                build_compatibility::UsesGatherMovement(offsets->build);
            if ((!airStrafeRequested.load() && !inputBhop && !g_slowWalkRequested.load() && !rage::NeedsFrameHook()) || stopping.load()) {
                UninstallStrafe();
                return;
            }
            if (!offsets || !build_compatibility::UsesGatherMovement(offsets->build)) {
                UninstallStrafe();
                return;
            }
            uintptr_t currentMoveRva = 0, gatherMovementRva = 0;
            std::uint32_t expectedStamp = 0, expectedImage = 0;
            const auto client = reinterpret_cast<uintptr_t>(GetModuleHandleW(arctic::names::ClientDll()));
            IMAGE_DOS_HEADER dos{};
            IMAGE_NT_HEADERS64 nt{};
            if (!client || !Read(client, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
                dos.e_lfanew <= 0 || dos.e_lfanew > 4096 || !Read(client + dos.e_lfanew, nt) ||
                nt.Signature != IMAGE_NT_SIGNATURE) {
                UninstallStrafe();
                return;
            }
            // Selected by module stamp, not build number: a relink keeps the layout
            // and the image size while changing the stamp, and the resolver's build
            // can lag the module actually loaded. The prefix reads below are the
            // real gate.
            switch (nt.FileHeader.TimeDateStamp) {
            case 0x6b171503u: // relink of the 14201 layout, identical image size
                currentMoveRva = 0xb60580; gatherMovementRva = 0xb5ae80;
                expectedStamp = 0x6b171503u; expectedImage = 0x2996000u;
                break;
            case 0x6b04b843u:
                currentMoveRva = 0xb60580; gatherMovementRva = 0xb5ae80;
                expectedStamp = 0x6b04b843u; expectedImage = 0x2996000u;
                break;
            case 0x6afd14c1u:
                currentMoveRva = 0xb5ba30; gatherMovementRva = 0xb56340;
                expectedStamp = 0x6afd14c1u; expectedImage = 0x298d000u;
                break;
            case 0x6af4a59cu:
                currentMoveRva = 0xb5af90; gatherMovementRva = 0xb558a0;
                expectedStamp = 0x6af4a59cu; expectedImage = 0x298a000u;
                break;
            default:
                UninstallStrafe();
                return;
            }
            if (nt.FileHeader.TimeDateStamp != expectedStamp || nt.OptionalHeader.SizeOfImage != expectedImage) {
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
            LogLine("hook create gather");
            const auto gatherCreated = MH_CreateHook(strafeGatherAddress,
                reinterpret_cast<void*>(OnGatherMovement), reinterpret_cast<void**>(&originalGatherMovement));
            ArcticRegisterHook(strafeGatherAddress, reinterpret_cast<void*>(originalGatherMovement));
            ArcticRegisterHook(strafeGatherAddress, reinterpret_cast<void*>(originalGatherMovement));
            if (gatherCreated != MH_OK) {
                UninstallStrafe();
                return;
            }
            LogLine("hook create move");
            const auto moveCreated = MH_CreateHook(strafeMoveAddress,
                reinterpret_cast<void*>(OnCurrentMove), reinterpret_cast<void**>(&originalCurrentMove));
            ArcticRegisterHook(strafeMoveAddress, reinterpret_cast<void*>(originalCurrentMove));
            ArcticRegisterHook(strafeMoveAddress, reinterpret_cast<void*>(originalCurrentMove));
            if (moveCreated != MH_OK) {
                UninstallStrafe();
                return;
            }
            // Enable both detours in one MinHook thread suspension.
            LogLine("hook enable");
            if (MH_QueueEnableHook(strafeGatherAddress) != MH_OK ||
                MH_QueueEnableHook(strafeMoveAddress) != MH_OK || MH_ApplyQueued() != MH_OK) {
                UninstallStrafe();
                return;
            }
            LogLine("install ok");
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
                !MovementTypeField(*offsets)) {
                Reset();
                return Action::None;
            }
            uintptr_t pawn = 0, clock = 0;
            int health = 0, tick = -1;
            std::uint32_t flags = 0;
            std::uint8_t moveType = 0;
            if (!Read(offsets->client + offsets->Global("dwLocalPlayerPawn"), pawn) || !pawn ||
                !Read(pawn + offsets->OptionalField("C_BaseEntity::m_iHealth"), health) || health <= 0 || health > 100 ||
                !Read(pawn + offsets->OptionalField("C_BaseEntity::m_fFlags"), flags) ||
                !Read(pawn + MovementTypeField(*offsets), moveType) || moveType != 2 ||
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
            if (slot == 0) {
            }
            { rage::CommandScope __rageScope1(command); original(self, slot, command); }
            if (slot == 0) {
            }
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
        if (build_compatibility::UsesGatherMovement(offsets->build)) return;
        // This build uses the reference's frame-based input path.
        if (GetForegroundWindow() != window || !(GetAsyncKeyState(VK_SPACE) & 0x8000) ||
            !Supported(*offsets)) {
            Reset(); return;
        }
        if (sampledOffsets != offsets) { if (!Reset()) return; sampledOffsets = offsets; }
        if (!offsets->globals.contains("dwLocalPlayerPawn") ||
            !offsets->fields.contains("C_BaseEntity::m_iHealth") ||
            !offsets->fields.contains("C_BaseEntity::m_fFlags") ||
            !MovementTypeField(*offsets)) {
            Reset();
            return;
        }
        uintptr_t pawn = 0;
        int health = 0;
        std::uint32_t flags = 0;
        std::uint8_t moveType = 0;
        if (!Read(offsets->client + offsets->Global("dwLocalPlayerPawn"), pawn) || !pawn ||
            !Read(pawn + offsets->OptionalField("C_BaseEntity::m_iHealth"), health) || health <= 0 || health > 100 ||
            !Read(pawn + offsets->OptionalField("C_BaseEntity::m_fFlags"), flags) ||
            !Read(pawn + MovementTypeField(*offsets), moveType) || moveType != 2) {
            Reset(); return;
        }
        ++calls;
        WriteJump(offsets, (flags & 1u) ? Action::Press : Action::Release);
    }
    void Maintain() {
        MaintainStrafe();
        if (stopping.load()) return;
        if (!requested.load() && !rage::NeedsInputHook()) {
            const auto offsets = runtime_offsets::Current();
            if (airStrafeRequested.load() && offsets &&
                !build_compatibility::UsesGatherMovement(offsets->build))
                SetStatus("Strafe: build " + std::to_string(offsets->build) +
                    " is not verified for movement hooks");
            else
                SetStatus(airStrafeRequested.load()
                    ? (strafeInstalled ? "Strafe: hook ready" : "Strafe: waiting for input hook")
                    : "Bhop: off");
            return;
        }
        if (menuOpen.load() || !gameWindow.load() || GetForegroundWindow() != gameWindow.load()) {
            std::lock_guard<std::mutex> lock(stateMutex);
            Reset(); SetStatus("Bhop: paused for menu/focus"); return;
        }
        const auto offsets = runtime_offsets::Current();
        if (!offsets || !Supported(*offsets)) {
            if (offsets && !build_compatibility::SupportsMovementLayout(offsets->build))
                SetStatus("Bhop: build " + std::to_string(offsets->build) +
                    " is not verified for movement hooks");
            else
                SetStatus("Bhop: waiting for supported movement offsets");
            return;
        }
        if (build_compatibility::UsesGatherMovement(offsets->build)) {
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
        ArcticRegisterHook(address, reinterpret_cast<void*>(original));
        if (MH_CreateHook(address, reinterpret_cast<void*>(OnCreateMove), reinterpret_cast<void**>(&original)) != MH_OK) {
            hookAddress = nullptr; SetStatus("Bhop: CreateMove hook creation failed"); return;
        }
        ArcticRegisterHook(address, reinterpret_cast<void*>(original));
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
        return status + " | calls " + std::to_string(calls.load()) + " | press writes " + std::to_string(presses.load()) + " | release writes " + std::to_string(releases.load()) + " | air strafe writes " + std::to_string(strafeWrites.load())
            + " | gather " + std::to_string(gatherCalls.load())
            + " | no-frame " + std::to_string(noFrame.load())
            + " | bad-ret " + std::to_string(wrongReturn.load())
            + " | read-fail " + std::to_string(readFail.load())
            + " | no-plan " + std::to_string(noPlan.load())
            + " | bad-view " + std::to_string(badView.load())
            + " | unsupported " + std::to_string(unsupported.load())
            + " | view " + std::to_string(probeViewPitch.load()) + "/" + std::to_string(probeViewYaw.load())
            + " speed " + std::to_string(probeSpeed.load())
            + " ms " + std::to_string(probeMaxSpeed.load())
            + " turn " + std::to_string(probeTurn.load())
            + " wish " + std::to_string(probeWish.load())
            + " rel " + std::to_string(probeRelative.load());
    }
} // namespace bunny_hop
