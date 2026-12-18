// Movement input adapter.
//
// Writes the jump bit and the movement axes twice per tick: once immediately
// before the movement function runs, and once after the gather has rebuilt the
// command from the keyboard. Whichever runs last before the command is read is
// the one that counts, so the position of the consumer no longer matters.
//
// Writes go to every plausible button/axis pair rather than one assumed base,
// so a shifted CBaseUserCmdPB cannot silently send them to a dead copy.
//
// Hook objects are created once and never removed while the process lives:
// MH_RemoveHook frees the trampoline without suspending threads.
extern "C" void ArcticRegisterHook(void* target, void* trampoline); // shim registry
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include <atomic>
#include <cmath>
#include <mutex>
#include <intrin.h>
#include <windows.h>
#include "src/runtime/ModuleNames.h"
#include "src/runtime/DiagnosticMode.hpp"
#include "src/movement/BunnyHop.hpp"
#include "src/movement/BunnyHopTick.hpp"
#include "src/movement/StrafeSolver.hpp"
#include "src/memory/LocalMemory.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "third_party/minhook/include/MinHook.h"

namespace bunny_hop {
    std::atomic<bool> g_slowWalkRequested{ false };
    std::atomic<float> g_slowWalkRatio{ 0.40f };

    void SetSlowWalk(bool enabled, float ratio) {
        g_slowWalkRequested.store(enabled);
        if (ratio > 0.01f && ratio <= 1.0f) g_slowWalkRatio.store(ratio);
    }

    namespace {
        using GatherMovement = void(__fastcall*)(uintptr_t, unsigned);
        using CurrentMove = void(__fastcall*)(uintptr_t, unsigned, bool);
        GatherMovement originalGather = nullptr;
        CurrentMove originalMove = nullptr;
        void* gatherAddress = nullptr;
        void* moveAddress = nullptr;
        bool installed = false, forceScan = false;
        std::vector<void*> tried;
        unsigned failedAttempts = 0;

        constexpr std::uint64_t inJump = 0x2ull;
        constexpr std::uintptr_t cmdButtons = 0x30;
        constexpr std::uintptr_t cmdAxes = 0x48;
        constexpr std::uintptr_t cmdBase = 0x228;
        constexpr std::uintptr_t scanLimit = 0x400;
        constexpr unsigned maxTargets = 3;
        constexpr float tickInterval = 1.f / 64.f;
        constexpr float airAccelerate = 12.f;
        constexpr std::uint64_t gatherPrologue = 0x244c894810245489ull;
        constexpr std::uint32_t movePrologue = 0x850fd285u;

        std::atomic<bool> requested{ false }, menuOpen{ true }, stopping{ false };
        std::atomic<HWND> gameWindow{ nullptr };
        std::atomic<bool> airStrafeRequested{ false };

        std::atomic<unsigned long long> gatherCalls{ 0 }, moveCalls{ 0 }, jumpWrites{ 0 },
            strafeWrites{ 0 }, wrongReturn{ 0 }, readFail{ 0 }, noPawn{ 0 }, badTarget{ 0 }, badState{ 0 };
        std::atomic<float> probeSpeed{ 0.f }, probeYaw{ 0.f }, probeMaxSpeed{ 0.f };
        std::atomic<unsigned> probeTargets{ 0 };

        std::mutex stateMutex, statusMutex, logMutex;
        std::string status = "Bhop: off";
        JumpMachine machine;
        std::uintptr_t commandBase = cmdBase, lastInput = 0;
        bool ownsJump = false, haveLastAxes = false, dumpLayout = false;
        int lastSide = 0;
        strafe_solver::Vec2 lastAxes{};
        unsigned long long livenessStamp = 0, livenessCount = 0, probeStamp = 0;

        struct Targets {
            std::uintptr_t base[maxTargets]{};
            unsigned count = 0;
        };
        template<class T> bool Read(uintptr_t address, T& value) {
            return local_memory::Read(address, &value, sizeof(value));
        }
        std::string Hex(std::uintptr_t value) {
            char buffer[24]{};
            std::snprintf(buffer, sizeof buffer, "0x%llX", static_cast<unsigned long long>(value));
            return buffer;
        }
        uintptr_t MovementTypeField(const runtime_offsets::Snapshot& offsets) {
            const auto actual = offsets.OptionalField("C_BaseEntity::m_nActualMoveType");
            return actual ? actual : offsets.OptionalField("C_BaseEntity::m_MoveType");
        }
        bool CurrentModules(const runtime_offsets::Snapshot& offsets) {
            return offsets.client == reinterpret_cast<uintptr_t>(GetModuleHandleW(arctic::names::ClientDll())) &&
                offsets.engine == reinterpret_cast<uintptr_t>(GetModuleHandleW(L"engine2.dll")) &&
                offsets.schema == reinterpret_cast<uintptr_t>(GetModuleHandleW(L"schemasystem.dll"));
        }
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
        void SetStatus(std::string text) {
            {
                std::lock_guard<std::mutex> lock(statusMutex);
                if (status == text) return;
                status = std::move(text);
            }
            LogLine(status);
        }
        bool Supported(const runtime_offsets::Snapshot& offsets) {
            int build = 0;
            return offsets.globals.contains("dwBuildNumber") &&
                build_compatibility::SupportsMovementLayout(offsets.build) &&
                build_compatibility::UsesGatherMovement(offsets.build) &&
                CurrentModules(offsets) &&
                Read(offsets.engine + offsets.Global("dwBuildNumber"), build) && build == offsets.build;
        }
        // ---- target discovery ------------------------------------------------
        bool ExpectedKeys(float& forward, float& left) {
            forward = ((GetAsyncKeyState('W') & 0x8000) ? 1.f : 0.f) -
                      ((GetAsyncKeyState('S') & 0x8000) ? 1.f : 0.f);
            left = ((GetAsyncKeyState('A') & 0x8000) ? 1.f : 0.f) -
                   ((GetAsyncKeyState('D') & 0x8000) ? 1.f : 0.f);
            return forward != 0.f || left != 0.f;
        }
        bool Plausible(uintptr_t address, bool space) {
            std::uint64_t word = 0, pressed = 0, released = 0;
            if (!Read(address, word) || !Read(address + 8, pressed) || !Read(address + 0x10, released)) return false;
            if (word & ~0xFFFFull) return false;
            if (pressed & ~0xFFFFull) return false;
            if (released & ~0xFFFFull) return false;
            if (((word & inJump) != 0) != space) return false;
            strafe_solver::Vec2 axes{};
            if (!Read(address + (cmdAxes - cmdButtons), axes)) return false;
            return std::isfinite(axes.x) && std::isfinite(axes.y) &&
                std::fabs(axes.x) <= 1.5f && std::fabs(axes.y) <= 1.5f;
        }
        bool Matches(uintptr_t address, float forward, float left) {
            strafe_solver::Vec2 axes{};
            if (!Read(address + (cmdAxes - cmdButtons), axes)) return false;
            return std::fabs(axes.x - forward) <= 0.02f && std::fabs(axes.y - left) <= 0.02f;
        }
        void Push(Targets& out, std::uintptr_t base) {
            if (out.count >= maxTargets) return;
            for (unsigned i = 0; i < out.count; ++i)
                if (out.base[i] == base) return;
            out.base[out.count++] = base;
        }
        // The remembered base always goes first so it is always written. Others
        // are added while they still look like a command: exact key match when
        // keys are held, sanity only otherwise.
        void Collect(uintptr_t input, bool space, Targets& out) {
            out.count = 0;
            float forward = 0.f, left = 0.f;
            const bool keys = ExpectedKeys(forward, left);
            if (Plausible(input + commandBase + cmdButtons, space) &&
                (!keys || Matches(input + commandBase + cmdButtons, forward, left)))
                Push(out, commandBase);
            for (std::uintptr_t b = cmdButtons; b <= scanLimit && out.count < maxTargets; b += 8) {
                const auto base = b - cmdButtons;
                if (base == commandBase) continue;
                const auto address = input + b;
                if (!Plausible(address, space)) continue;
                if (keys && !Matches(address, forward, left)) continue;
                Push(out, base);
            }
            // A key match at a new base is the strongest signal we get.
            if (keys && out.count > 1 && out.base[1] != commandBase) commandBase = out.base[1];
        }
        void DumpLayout(uintptr_t input, bool space, float forward, float left) {
            LogLine("dump space=" + std::to_string(space ? 1 : 0) +
                " f=" + std::to_string(forward) + " l=" + std::to_string(left));
            for (std::uintptr_t b = 0x00; b <= 0x300; b += 8) {
                std::uint64_t word = 0;
                if (!Read(input + b, word)) continue;
                if (word & ~0xFFFFull) continue;
                LogLine("dump +" + Hex(b) + " w=" + Hex(word) +
                    " j=" + (((word & inJump) != 0) ? "1" : "0") +
                    " pair=" + (Matches(input + b, forward, left) ? "1" : "0"));
            }
        }
        // ---- writes ----------------------------------------------------------
        bool WriteJumpAt(uintptr_t address, const JumpMachine::Edge& edge) {
            std::uint64_t value = 0, pressed = 0, released = 0;
            if (!Read(address, value) || !Read(address + 8, pressed) || !Read(address + 0x10, released))
                return false;
            const auto set = [](std::uint64_t& word, bool on) {
                if (on) word |= inJump; else word &= ~inJump;
            };
            set(value, edge.value);
            set(pressed, edge.pressed);
            set(released, edge.released);
            if (!local_memory::Write(address, &value, sizeof value)) return false;
            if (!local_memory::Write(address + 8, &pressed, sizeof pressed)) return false;
            if (!local_memory::Write(address + 0x10, &released, sizeof released)) return false;
            return true;
        }
        void WriteJump(uintptr_t input, const Targets& targets, const JumpMachine::Edge& edge) {
            bool any = false;
            for (unsigned i = 0; i < targets.count; ++i)
                if (WriteJumpAt(input + targets.base[i] + cmdButtons, edge)) any = true;
            if (any) { lastInput = input; ++jumpWrites; }
        }
        void ReleaseJump(uintptr_t input, const Targets& targets) {
            if (!ownsJump) return;
            const auto at = input ? input : lastInput;
            if (!at) { ownsJump = false; return; }
            for (unsigned i = 0; i < targets.count; ++i) {
                const auto address = at + targets.base[i] + cmdButtons;
                std::uint64_t value = 0, pressed = 0, released = 0;
                if (!Read(address, value) || !Read(address + 8, pressed) || !Read(address + 0x10, released))
                    continue;
                value &= ~inJump;
                pressed &= ~inJump;
                released |= inJump;
                local_memory::Write(address, &value, sizeof value);
                local_memory::Write(address + 8, &pressed, sizeof pressed);
                local_memory::Write(address + 0x10, &released, sizeof released);
            }
            ownsJump = false;
        }
        bool WriteAxes(uintptr_t input, const Targets& targets, strafe_solver::Vec2 axes) {
            bool any = false;
            for (unsigned i = 0; i < targets.count; ++i) {
                const auto address = input + targets.base[i] + cmdAxes;
                strafe_solver::Vec2 current{};
                if (Read(address, current) &&
                    std::fabs(current.x - axes.x) <= 0.001f &&
                    std::fabs(current.y - axes.y) <= 0.001f) continue;
                if (local_memory::Write(address, &axes, sizeof axes)) any = true;
            }
            return any;
        }
        void Apply(uintptr_t input) {
            std::lock_guard<std::mutex> lock(stateMutex);
            const auto offsets = runtime_offsets::Current();
            if (!offsets || !CurrentModules(*offsets)) { ++readFail; return; }
            const bool focused = gameWindow.load() && GetForegroundWindow() == gameWindow.load();
            const bool bhop = requested.load() && focused && !menuOpen.load();
            const bool strafe = airStrafeRequested.load() && focused && !menuOpen.load();
            const bool slow = g_slowWalkRequested.load() && focused && !menuOpen.load();
            Targets targets{};
            targets.base[0] = commandBase;
            targets.count = 1;
            if (stopping.load() || runtime_diagnostics::Bypassed() || (!bhop && !strafe && !slow)) {
                ReleaseJump(input, targets);
                machine.Reset();
                return;
            }
            const auto pawnOffset = offsets->Global("dwLocalPlayerPawn");
            const auto viewOffset = offsets->Global("dwViewAngles");
            const auto healthOffset = offsets->OptionalField("C_BaseEntity::m_iHealth");
            const auto flagsOffset = offsets->OptionalField("C_BaseEntity::m_fFlags");
            const auto moveTypeOffset = MovementTypeField(*offsets);
            const auto velocityOffset = offsets->OptionalField("C_BaseEntity::m_vecAbsVelocity");
            const auto servicesOffset = offsets->OptionalField("C_BasePlayerPawn::m_pMovementServices");
            const auto speedOffset = offsets->OptionalField("CPlayer_MovementServices::m_flMaxspeed");
            const auto waterOffset = offsets->OptionalField("C_BaseEntity::m_waterLevel");
            const auto frictionOffset = offsets->OptionalField("C_BaseEntity::m_surfaceFriction");
            if (!pawnOffset || !viewOffset || !healthOffset || !flagsOffset || !moveTypeOffset ||
                !velocityOffset || !servicesOffset || !speedOffset) { ++badState; return; }

            uintptr_t pawn = 0, services = 0;
            int health = 0;
            std::uint32_t flags = 0;
            std::uint8_t moveType = 0, water = 0;
            strafe_solver::Vec2 velocity{}, view{};
            float maxSpeed = 0.f, surface = 1.f;
            if (!Read(offsets->client + pawnOffset, pawn) || !pawn) {
                ++noPawn;
                ReleaseJump(input, targets);
                machine.Reset();
                return;
            }
            if (!Read(pawn + healthOffset, health) || health <= 0 || health > 100 ||
                !Read(pawn + flagsOffset, flags) ||
                !Read(pawn + moveTypeOffset, moveType) ||
                !Read(pawn + velocityOffset, velocity) ||
                (waterOffset && !Read(pawn + waterOffset, water))) {
                ++readFail;
                ReleaseJump(input, targets);
                machine.Reset();
                return;
            }
            if (moveType != 2) { ++badState; machine.Reset(); return; }

            const bool grounded = (flags & 1u) != 0;
            const bool space = (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;

            Collect(input, space, targets);
            probeTargets = targets.count;
            if (targets.count == 0) {
                ++badTarget;
                ReleaseJump(input, targets);
                return;
            }
            if (dumpLayout) {
                float df = 0.f, dl = 0.f;
                ExpectedKeys(df, dl);
                DumpLayout(input, space, df, dl);
                dumpLayout = false;
            }
            if (bhop) {
                if (machine.Update(space, grounded)) {
                    WriteJump(input, targets, machine.edge());
                    ownsJump = machine.value();
                }
            } else {
                ReleaseJump(input, targets);
                machine.Reset();
            }

            strafe_solver::Vec2 native{};
            if (!Read(input + targets.base[0] + cmdAxes, native) ||
                !std::isfinite(native.x) || !std::isfinite(native.y)) { ++readFail; return; }
            const bool ours = haveLastAxes &&
                std::fabs(native.x - lastAxes.x) <= 0.01f && std::fabs(native.y - lastAxes.y) <= 0.01f;
            strafe_solver::Vec2 out = native;
            bool write = false;

            if (slow && grounded && !ours) {
                const float magnitude = std::hypot(native.x, native.y);
                if (magnitude >= 0.5f) {
                    float ratio = g_slowWalkRatio.load();
                    if (!(ratio > 0.05f) || ratio > 1.f) ratio = 0.40f;
                    out = { native.x * ratio, native.y * ratio };
                    write = true;
                }
            }

            if (strafe && !grounded && water < 2) {
                if (!Read(offsets->client + viewOffset, view) ||
                    !Read(pawn + servicesOffset, services) || !services ||
                    !Read(services + speedOffset, maxSpeed)) { ++badState; return; }
                if (frictionOffset) {
                    float friction = 0.f;
                    if (Read(pawn + frictionOffset, friction) && friction > 0.f && friction <= 10.f)
                        surface = friction;
                }
                const float speed = std::hypot(velocity.x, velocity.y);
                // Above max speed is the normal bhop case, not a reason to stop.
                const bool usable = std::isfinite(view.y) && std::fabs(view.y) <= 180.1f &&
                    std::isfinite(maxSpeed) && maxSpeed > 1.f && maxSpeed <= 1000.f &&
                    std::isfinite(speed) && speed > 0.5f && speed <= maxSpeed * 2.5f;
                if (usable) {
                    const float budget = airAccelerate * tickInterval * maxSpeed * surface;
                    const int pressedSide = native.y > 0.5f ? 1 : native.y < -0.5f ? -1 : 0;
                    const int side = strafe_solver::choose_side(velocity, view.y, pressedSide, lastSide);
                    strafe_solver::Vec2 solved{};
                    if (strafe_solver::axes(velocity, view.y, budget, side, solved)) {
                        out = solved;
                        write = true;
                        lastSide = side;
                    }
                    probeSpeed = speed;
                    probeYaw = view.y;
                    probeMaxSpeed = maxSpeed;
                }
            }

            if (write && (std::fabs(out.x - native.x) > 0.001f || std::fabs(out.y - native.y) > 0.001f)) {
                if (WriteAxes(input, targets, out)) {
                    lastAxes = out;
                    haveLastAxes = true;
                    ++strafeWrites;
                }
            }
        }
        bool CallSiteOk(uintptr_t ret, uintptr_t gather) {
            if (ret < 5) return false;
            const auto* p = reinterpret_cast<const unsigned char*>(ret - 5);
            if (p[0] != 0xE8) return false;
            int32_t rel = 0;
            for (int i = 0; i < 4; ++i) reinterpret_cast<unsigned char*>(&rel)[i] = p[1 + i];
            return ret + static_cast<std::intptr_t>(rel) == gather;
        }

        void __fastcall OnGatherMovement(uintptr_t input, unsigned slot) {
            if (!originalGather) return;
            reinterpret_cast<uintptr_t(__fastcall*)(uintptr_t, unsigned)>(originalGather)(input, slot);
            if (slot != 0 || !input || !installed) return;
            const auto ret = reinterpret_cast<std::uintptr_t>(_ReturnAddress());
            const auto gather = reinterpret_cast<std::uintptr_t>(gatherAddress);
            const auto client = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(arctic::names::ClientDll()));
            if (!CallSiteOk(ret, gather) && !(client && ret >= client && ret < client + 0x4000000)) {
                ++wrongReturn;
                return;
            }
            ++gatherCalls;
            Apply(input);
        }

        // Pre-write: runs before the movement function touches the command.
        void __fastcall OnCurrentMove(uintptr_t input, unsigned slot, bool active) {
            if (originalMove && slot == 0 && active && input && installed) {
                ++moveCalls;
                Apply(input);
            }
            if (originalMove)
                reinterpret_cast<CurrentMove>(originalMove)(input, slot, active);
        }
        bool TextRange(uintptr_t base, uintptr_t& outBase, std::size_t& outSize) {
            IMAGE_DOS_HEADER dos{};
            if (!Read(base, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0 || dos.e_lfanew > 0x1000)
                return false;
            const uintptr_t ntAddr = base + dos.e_lfanew;
            IMAGE_NT_HEADERS64 nt{};
            if (!Read(ntAddr, nt) || nt.Signature != IMAGE_NT_SIGNATURE)
                return false;
            const uintptr_t secAddr = ntAddr + 4 + sizeof(IMAGE_FILE_HEADER) + nt.FileHeader.SizeOfOptionalHeader;
            for (WORD i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
                IMAGE_SECTION_HEADER sh{};
                if (!Read(secAddr + i * sizeof(IMAGE_SECTION_HEADER), sh))
                    return false;
                if (sh.Characteristics & IMAGE_SCN_MEM_EXECUTE) {
                    outBase = base + sh.VirtualAddress;
                    outSize = sh.Misc.VirtualSize;
                    return outSize > 0x1000;
                }
            }
            return false;
        }

        std::vector<std::size_t> FindAll(uintptr_t textBase, std::size_t textSize, const int* pat, std::size_t n) {
            std::vector<std::size_t> hits;
            const auto* p = reinterpret_cast<const unsigned char*>(textBase);
            if (!p || n == 0) return hits;
            for (std::size_t i = 0; i + n <= textSize; ++i) {
                bool ok = true;
                for (std::size_t j = 0; j < n; ++j) {
                    if (pat[j] >= 0 && p[i + j] != static_cast<unsigned char>(pat[j])) { ok = false; break; }
                }
                if (ok) {
                    hits.push_back(i);
                    if (hits.size() > 256) break;
                }
            }
            return hits;
        }

        bool FunctionStart(uintptr_t address) {
            unsigned char before = 0;
            if (!Read(address - 1, before)) return false;
            return before == 0xCC || before == 0xC3 || before == 0x90 || before == 0x00;
        }
        bool GatherPrologue(uintptr_t address) {
            std::uint64_t probe = 0;
            return Read(address, probe) && probe == gatherPrologue;
        }
        bool MovePrologue(uintptr_t address) {
            std::uint32_t probe = 0;
            return Read(address, probe) && probe == movePrologue;
        }
        std::uintptr_t FindGather(std::uintptr_t client) {
            std::uintptr_t textBase = 0;
            std::size_t textSize = 0;
            if (!TextRange(client, textBase, textSize)) return 0;
            const int sig[] = { 0x89, 0x54, 0x24, 0x10, 0x48, 0x89, 0x4C, 0x24, 0x08 };
            const auto hits = FindAll(textBase, textSize, sig, 9);
            LogLine("scan hits=" + std::to_string(hits.size()));
            for (const auto hit : hits) {
                const auto address = textBase + hit;
                if (std::find(tried.begin(), tried.end(), reinterpret_cast<void*>(address)) != tried.end())
                    continue;
                if (!GatherPrologue(address) || !FunctionStart(address)) continue;
                const auto rva = static_cast<std::uintptr_t>(address - client);
                if (rva >= 0xa00000ull && rva <= 0xd00000ull) return address;
            }
            return 0;
        }
        bool HookGather(std::uintptr_t gather) {
            gatherAddress = reinterpret_cast<void*>(gather);
            if (MH_CreateHook(gatherAddress, reinterpret_cast<void*>(OnGatherMovement),
                              reinterpret_cast<void**>(&originalGather)) != MH_OK || !originalGather) {
                LogLine("install failed: gather hook");
                gatherAddress = nullptr;
                originalGather = nullptr;
                return false;
            }
            ArcticRegisterHook(gatherAddress, reinterpret_cast<void*>(originalGather));
            if (MH_QueueEnableHook(gatherAddress) != MH_OK || MH_ApplyQueued() != MH_OK) {
                LogLine("install failed: gather enable");
                MH_DisableHook(gatherAddress);
                gatherAddress = nullptr;
                originalGather = nullptr;
                return false;
            }
            return true;
        }
        void HookMove(std::uintptr_t move) {
            if (moveAddress || !move) return;
            moveAddress = reinterpret_cast<void*>(move);
            if (MH_CreateHook(moveAddress, reinterpret_cast<void*>(OnCurrentMove),
                              reinterpret_cast<void**>(&originalMove)) != MH_OK || !originalMove) {
                LogLine("move hook failed; post-write only");
                moveAddress = nullptr;
                originalMove = nullptr;
                return;
            }
            ArcticRegisterHook(moveAddress, reinterpret_cast<void*>(originalMove));
            if (MH_QueueEnableHook(moveAddress) != MH_OK || MH_ApplyQueued() != MH_OK) {
                LogLine("move enable failed; post-write only");
                MH_DisableHook(moveAddress);
                moveAddress = nullptr;
                originalMove = nullptr;
            }
        }

        bool EnsureHooks() {
            if (installed) return true;
            const auto client = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(arctic::names::ClientDll()));
            if (!client) return false;
            IMAGE_DOS_HEADER dos{};
            IMAGE_NT_HEADERS64 nt{};
            if (!Read(client, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0 ||
                dos.e_lfanew > 0x1000 || !Read(client + dos.e_lfanew, nt) ||
                nt.Signature != IMAGE_NT_SIGNATURE) return false;
            std::uintptr_t gather = 0, move = 0;
            if (!forceScan) {
                switch (nt.FileHeader.TimeDateStamp) {
                case 0x6b171503u:
                case 0x6b04b843u: gather = client + 0xb5ae80; move = client + 0xb60580; break;
                case 0x6afd14c1u: gather = client + 0xb56340; move = client + 0xb5ba30; break;
                case 0x6af4a59cu: gather = client + 0xb558a0; move = client + 0xb5af90; break;
                default: break;
                }
                if (gather && (!GatherPrologue(gather) ||
                    std::find(tried.begin(), tried.end(), reinterpret_cast<void*>(gather)) != tried.end()))
                    gather = 0;
                if (move && !MovePrologue(move)) move = 0;
            }
            if (!gather) { gather = FindGather(client); forceScan = false; }
            if (!gather) { LogLine("install failed: gather not found"); return false; }
            tried.push_back(reinterpret_cast<void*>(gather));
            if (!HookGather(gather)) return false;
            HookMove(move);
            installed = true;
            livenessCount = gatherCalls.load();
            livenessStamp = GetTickCount64();
            LogLine("install ok gather=" + Hex(static_cast<std::uintptr_t>(gather - client)) +
                " move=" + (move ? Hex(static_cast<std::uintptr_t>(move - client)) : std::string("-")));
            return true;
        }

        void Uninstall(bool remove) {
            if (moveAddress) {
                MH_DisableHook(moveAddress);
                if (remove) MH_RemoveHook(moveAddress);
                moveAddress = nullptr;
            }
            if (gatherAddress) {
                MH_DisableHook(gatherAddress);
                if (remove) MH_RemoveHook(gatherAddress);
                gatherAddress = nullptr;
            }
            originalMove = nullptr;
            originalGather = nullptr;
            installed = false;
            ownsJump = false;
            haveLastAxes = false;
            machine.Reset();
        }
    } // namespace
    void SetContext(HWND window, bool enabled, bool open, bool airStrafe) {
        airStrafeRequested = airStrafe;
        std::lock_guard<std::mutex> lock(stateMutex);
        gameWindow = window;
        requested = enabled;
        menuOpen = open;
        if (!enabled || open || stopping.load()) {
            Targets targets{};
            targets.base[0] = commandBase;
            targets.count = 1;
            ReleaseJump(0, targets);
            machine.Reset();
            lastSide = 0;
        }
    }

    void Maintain() {
        if (stopping.load()) { Uninstall(false); return; }
        const bool wantBhop = requested.load();
        const bool wantStrafe = airStrafeRequested.load();
        const bool wantSlow = g_slowWalkRequested.load();
        if (!wantBhop && !wantStrafe && !wantSlow) {
            if (installed) Uninstall(false);
            SetStatus("Bhop: off");
            return;
        }
        const auto offsets = runtime_offsets::Current();
        if (!offsets || !Supported(*offsets)) {
            if (installed) Uninstall(false);
            SetStatus(offsets && !build_compatibility::SupportsMovementLayout(offsets->build)
                ? "Bhop: build " + std::to_string(offsets->build) + " is not verified for movement hooks"
                : "Bhop: waiting for supported movement offsets");
            return;
        }
        if (!EnsureHooks()) { SetStatus("Bhop: waiting for input hook"); return; }
        const auto calls = gatherCalls.load();
        if (calls != livenessCount) {
            livenessCount = calls;
            livenessStamp = GetTickCount64();
            failedAttempts = 0;
        } else if (GetTickCount64() - livenessStamp > 6000 && failedAttempts < 6 &&
                   gameWindow.load() && GetForegroundWindow() == gameWindow.load()) {
            LogLine("gather silent; rebinding attempt " + std::to_string(failedAttempts + 1));
            ++failedAttempts;
            forceScan = true;
            Uninstall(false);
            livenessStamp = GetTickCount64();
            SetStatus("Bhop: input hook silent; rebinding");
            return;
        }
        if (GetTickCount64() - probeStamp > 1000) {
            probeStamp = GetTickCount64();
            LogLine("tick calls=" + std::to_string(gatherCalls.load()) +
                " move=" + std::to_string(moveCalls.load()) +
                " jump=" + std::to_string(jumpWrites.load()) +
                " axes=" + std::to_string(strafeWrites.load()) +
                " targets=" + std::to_string(probeTargets.load()) +
                " no-pawn=" + std::to_string(noPawn.load()) +
                " bad-target=" + std::to_string(badTarget.load()) +
                " bad-state=" + std::to_string(badState.load()) +
                " read-fail=" + std::to_string(readFail.load()) +
                " bad-ret=" + std::to_string(wrongReturn.load()) +
                " in=" + Hex(lastInput) + " base=" + Hex(commandBase) +
                " side=" + std::to_string(lastSide) +
                " speed=" + std::to_string(probeSpeed.load()) +
                " yaw=" + std::to_string(probeYaw.load()) +
                " max=" + std::to_string(probeMaxSpeed.load()));
        }
        if (menuOpen.load() || !gameWindow.load() || GetForegroundWindow() != gameWindow.load()) {
            {
                std::lock_guard<std::mutex> lock(stateMutex);
                Targets targets{};
                targets.base[0] = commandBase;
                targets.count = 1;
                ReleaseJump(0, targets);
            }
            SetStatus("Bhop: paused for menu/focus");
            return;
        }
        SetStatus(std::string("Bhop: ") + (wantBhop ? "armed" : "off") +
            (wantStrafe ? " | strafe armed" : "") + " | base " + Hex(commandBase));
    }

    bool Stop() {
        stopping = true;
        requested = false;
        airStrafeRequested = false;
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            Targets targets{};
            targets.base[0] = commandBase;
            targets.count = 1;
            ReleaseJump(0, targets);
        }
        Uninstall(true);
        return true;
    }

    std::string Status() {
        std::lock_guard<std::mutex> lock(statusMutex);
        return status + " | calls " + std::to_string(gatherCalls.load()) +
            " | move " + std::to_string(moveCalls.load()) +
            " | jump " + std::to_string(jumpWrites.load()) +
            " | axes " + std::to_string(strafeWrites.load()) +
            " | targets " + std::to_string(probeTargets.load()) +
            " | base " + Hex(commandBase) +
            " | speed " + std::to_string(probeSpeed.load());
    }
} // namespace bunny_hop