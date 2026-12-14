#pragma once

#include "src/memory/LocalMemory.hpp"
#include <filesystem>
#include "src/paths/ArcticPaths.hpp"
#include "src/runtime/DiagnosticMode.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "third_party/lootline/ArcticLootlineAdapter.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <vector>
#include "../../rage/RageBot.hpp"

namespace camera_runtime {
namespace {

// ---------------------------------------------------------------------------
// Third person: move CViewSetup::m_vecOrigin back along the view forward
// vector inside ClientMode::OverrideView.
//
// CViewSetup (verified across public sources, stable for several builds):
//     m_flFov          0x498   float
//     m_vecOrigin      0x4A0   Vector
//     m_angViewAngles  0x4B8   QAngle
//
// Finding OverrideView: it is NOT identifiable by touching 0x498. That
// displacement appears in 169 functions and the score ranking produced
// candidates that are never called. The unique signature is the argument
// setup - `48 8B FA E8` = `mov rdi, rdx; call rel32`, i.e. the function
// copying the CViewSetup* into rdi before delegating. Candidate = that
// instruction, walked back to the enclosing prologue.
// ---------------------------------------------------------------------------

struct Vec3 {
    float x, y, z;
};

inline const std::filesystem::path kProbePath = arctic::paths::DataFile(L"override-probe.txt");

constexpr uintptr_t kSetupFov = 0x498;
constexpr uintptr_t kSetupOrigin = 0x4A0;
constexpr uintptr_t kSetupAngles = 0x4B8;
constexpr uintptr_t kViewAnglesRva = 0x2574BE8;

using FovGetter = float(__fastcall*)(uintptr_t);
using OverrideFn = void(__fastcall*)(void*, void*, std::uint64_t, std::uint64_t, unsigned long);

FovGetter originalFov = nullptr;
OverrideFn originalView = nullptr;
void* fovHookAddress = nullptr;
void* viewHookAddress = nullptr;
bool fovInstalled = false, viewInstalled = false;

std::atomic<bool> fovEnabled{false}, thirdEnabled{false}, stopping{false}, thirdLive{false};
std::atomic<float> requestedFov{90.f};
std::atomic<float> thirdDistance{150.f};
std::atomic<int> toggleKey{VK_F7};
std::atomic<bool> overrideScope{false};
std::atomic<int> scopeKey{VK_F8};
std::atomic<const char*> status{"Camera: off"};
std::atomic<uintptr_t> boundClient{0};
std::atomic<int> boundBuild{0};
std::atomic<uintptr_t> viewAnglesAddress{0};

std::atomic<bool> setupLocked{false};
std::atomic<bool> candidateRejected{false};
std::atomic<unsigned> hookCalls{0};
std::atomic<unsigned long long> lastHookCall{0};

int g_pass = 0;
int g_lockedPass = 0;
ULONGLONG nextCameraAttempt = 0;

struct Candidate {
    uintptr_t address;
    int score;
};
std::vector<Candidate> g_candidates;
std::size_t g_candidateIndex = 0;
bool g_built = false;
bool g_probeInstalled = false;
ULONGLONG g_probeDeadline = 0;
ULONGLONG g_nextProbe = 0;

template <class T> bool Read(uintptr_t address, T& value) {
    return address && local_memory::Read(address, &value, sizeof(value));
}

void LogRaw(const char* text) {
    try {
        std::ofstream o(kProbePath, std::ios::app);
        o << text;
    } catch (...) {}
}

bool AngleNear(float a, float b, float tolerance) {
    if (!std::isfinite(a) || !std::isfinite(b))
        return false;
    float delta = std::fabs(a - b);
    if (delta <= tolerance)
        return true;
    delta = std::fabs(delta - 360.f);
    return delta <= tolerance;
}

// ---------------------------------------------------------------------------
// player state
// ---------------------------------------------------------------------------
int ScopedState(const runtime_offsets::Snapshot& offsets) {
    const auto scoped = offsets.OptionalField("C_CSPlayerPawn::m_bIsScoped");
    const auto slot = offsets.globals.find("dwLocalPlayerPawn");
    if (!scoped || slot == offsets.globals.end())
        return -1;
    uintptr_t pawn = 0;
    if (!Read(offsets.client + slot->second, pawn) || !pawn)
        return -1;
    std::uint8_t value = 0;
    if (!Read(pawn + scoped, value))
        return -1;
    return value ? 1 : 0;
}

int AliveState(const runtime_offsets::Snapshot& offsets) {
    const auto health = offsets.OptionalField("C_BaseEntity::m_iHealth");
    const auto slot = offsets.globals.find("dwLocalPlayerPawn");
    if (!health || slot == offsets.globals.end())
        return -1;
    uintptr_t pawn = 0;
    if (!Read(offsets.client + slot->second, pawn) || !pawn)
        return -1;
    int hp = 0;
    if (!Read(pawn + health, hp))
        return -1;
    return hp > 0 ? 1 : 0;
}

// ---------------------------------------------------------------------------
// PE walking
// ---------------------------------------------------------------------------
struct PeImage {
    struct Region {
        uintptr_t address;
        size_t size;
    } region[16];
    size_t count;
};

bool ReadExecRegions(uintptr_t base, PeImage& image) {
    image.count = 0;
    IMAGE_DOS_HEADER dos{};
    if (!local_memory::Read(base, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE)
        return false;
    IMAGE_NT_HEADERS64 nt{};
    if (!local_memory::Read(base + dos.e_lfanew, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE)
        return false;

    // Section headers live past the 264-byte headers; read them from the target.
    const uintptr_t table =
        base + dos.e_lfanew + sizeof(DWORD) + sizeof(IMAGE_FILE_HEADER) + nt.FileHeader.SizeOfOptionalHeader;
    for (unsigned i = 0; i < nt.FileHeader.NumberOfSections && image.count < 16; ++i) {
        IMAGE_SECTION_HEADER section{};
        if (!local_memory::Read(table + i * sizeof(IMAGE_SECTION_HEADER), &section, sizeof(section)))
            continue;
        if (!(section.Characteristics & IMAGE_SCN_MEM_EXECUTE))
            continue;
        const size_t size = section.Misc.VirtualSize ? section.Misc.VirtualSize : section.SizeOfRawData;
        if (!size || size > 0x4000000)
            continue;
        image.region[image.count].address = base + section.VirtualAddress;
        image.region[image.count].size = size;
        ++image.count;
    }
    return image.count > 0;
}

// The known OverrideView prologues, in order of specificity.
int MatchOverridePrologue(uintptr_t start) {
    static const unsigned char sigA[] = {0x40, 0x53, 0x57, 0x48, 0x83, 0xEC, 0x58, 0x48, 0x8B, 0xFA, 0xE8}; // verified
    static const unsigned char sigB[] = {0x40, 0x57, 0x48, 0x83, 0xEC, 0, 0x48, 0x8B,
                                         0xFA, 0xE8, 0,    0,    0,    0, 0xBA}; // imm8 wild
    static const unsigned char sigC[] = {
        0x48, 0x89, 0x5C, 0x24, 0,    0x48, 0x89, 0x6C, 0x24, 0,    0x48, 0x89,
        0x74, 0x24, 0,    0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC}; // imm8 wild x4

    unsigned char head[24]{};
    if (!local_memory::Read(start, head, sizeof(head)))
        return 0;
    if (std::memcmp(head, sigA, sizeof(sigA)) == 0)
        return 100;

    bool ok = true;
    for (std::size_t i = 0; i < sizeof(sigB); ++i) {
        if (i == 5 || i == 10 || i == 11 || i == 12 || i == 13)
            continue;
        if (head[i] != sigB[i]) {
            ok = false;
            break;
        }
    }
    if (ok)
        return 90;

    ok = true;
    for (std::size_t i = 0; i < sizeof(sigC) && i < sizeof(head); ++i) {
        if (i == 4 || i == 8 || i == 14 || i == 21)
            continue;
        if (head[i] != sigC[i]) {
            ok = false;
            break;
        }
    }
    return ok ? 80 : 0;
}

void AddCandidate(uintptr_t address, int score) {
    if (!address)
        return;
    for (auto& entry : g_candidates) {
        if (entry.address == address) {
            if (score > entry.score)
                entry.score = score;
            return;
        }
    }
    g_candidates.push_back({address, score});
}

// `48 8B FA` (mov rdi,rdx) followed by E8 (call) - the OverrideView argument
// setup. The function entry is 5..17 bytes before it, at a prologue.
void ScanArgumentAnchors(uintptr_t base, std::ofstream& log) {
    PeImage image{};
    if (!ReadExecRegions(base, image)) {
        log << "pe unreadable\n";
        return;
    }
    static const unsigned char anchor[] = {0x48, 0x8B, 0xFA};
    constexpr std::size_t chunk = 0x10000;
    std::vector<unsigned char> buf(chunk + 8);
    int hits = 0;

    for (std::size_t s = 0; s < image.count; ++s) {
        const uintptr_t begin = image.region[s].address;
        const std::size_t size = image.region[s].size;
        for (std::size_t off = 0; off < size; off += chunk) {
            const std::size_t want = (std::min)(chunk + 8, size - off);
            if (!local_memory::Read(begin + off, buf.data(), want))
                continue;
            for (std::size_t i = 0; i + 4 < want; ++i) {
                if (std::memcmp(buf.data() + i, anchor, sizeof(anchor)) != 0)
                    continue;
                if (buf[i + 3] != 0xE8)
                    continue; // call rel32
                const uintptr_t hit = begin + off + i;
                ++hits;

                // Walk back over the prologue to the entry point.
                unsigned char back[20]{};
                const uintptr_t window = (hit - begin > sizeof(back)) ? hit - sizeof(back) : begin;
                const std::size_t span = static_cast<std::size_t>(hit - window);
                if (!local_memory::Read(window, back, span))
                    continue;

                uintptr_t best = 0;
                int bestScore = 0;
                for (std::size_t k = 0; k < span; ++k) {
                    const uintptr_t candidate = window + k;
                    const int score = MatchOverridePrologue(candidate);
                    if (score > bestScore) {
                        bestScore = score;
                        best = candidate;
                    }
                }

                char line[128];
                std::snprintf(line, sizeof(line), "anchor 0x%llX -> 0x%llX score=%d\n",
                              (unsigned long long)(hit - base), (unsigned long long)(best ? best - base : 0),
                              bestScore);
                log << line;

                if (best)
                    AddCandidate(best, bestScore);
                else if ((hit & 0xF) == 0)
                    AddCandidate(hit, 10); // bare, low priority
            }
        }
    }
    char line[48];
    std::snprintf(line, sizeof(line), "anchors=%d\n", hits);
    log << line;
}

void BuildCandidates(uintptr_t base) {
    g_built = true;
    g_candidates.clear();

    {
        char line[128];
        std::snprintf(line, sizeof(line), "build=%d base=0x%llX viewAngles=0x%llX\n", boundBuild.load(),
                      (unsigned long long)base, (unsigned long long)viewAnglesAddress.load());
        std::ofstream o(kProbePath, std::ios::trunc);
        o << line;
    }
    std::ofstream log(kProbePath, std::ios::app);

    // 1. literal signatures, best first
    const char* signatures[] = {"40 53 57 48 83 EC 58 48 8B FA E8", "40 57 48 83 EC ? 48 8B FA E8 ? ? ? ? BA",
                                "48 89 5C 24 ? 48 89 6C 24 ? 48 89 74 24 ? 57 41 56 41 57 48 83 EC ? 48 8B FA E8"};
    for (std::size_t i = 0; i < sizeof(signatures) / sizeof(signatures[0]); ++i) {
        const auto found = M::FindPattern("client.dll", signatures[i]);
        if (!found)
            continue;
        const uintptr_t address = reinterpret_cast<uintptr_t>(found);
        AddCandidate(address, 1000 - static_cast<int>(i) * 10);
        char line[112];
        std::snprintf(line, sizeof(line), "sig%llu 0x%llX\n", (unsigned long long)i,
                      (unsigned long long)(address - base));
        log << line;
    }

    // 2. mov rdi,rdx; call  -> the OverrideView argument setup
    ScanArgumentAnchors(base, log);

    std::sort(g_candidates.begin(), g_candidates.end(),
              [](const Candidate& a, const Candidate& b) { return a.score > b.score; });

    char line[64];
    std::snprintf(line, sizeof(line), "candidates=%llu\n", (unsigned long long)g_candidates.size());
    log << line;
    const std::size_t shown = (std::min)(g_candidates.size(), static_cast<std::size_t>(12));
    for (std::size_t i = 0; i < shown; ++i) {
        std::snprintf(line, sizeof(line), "order %llu: 0x%llX score=%d\n", (unsigned long long)i,
                      (unsigned long long)(g_candidates[i].address - base), g_candidates[i].score);
        log << line;
    }
    log.flush();
}

// ---------------------------------------------------------------------------
// validation + apply
// ---------------------------------------------------------------------------
bool ValidateSetup(uintptr_t setup) {
    float fov = 0.f;
    if (!Read(setup + kSetupFov, fov))
        return false;
    if (!std::isfinite(fov) || fov < 1.5f || fov > 179.f)
        return false;
    if (g_pass >= 2)
        return true;

    float angles[3]{};
    if (!Read(setup + kSetupAngles, angles))
        return false;
    if (!std::isfinite(angles[0]) || !std::isfinite(angles[1]))
        return false;
    if (std::fabs(angles[0]) > 90.5f)
        return false;

    Vec3 origin{};
    if (!Read(setup + kSetupOrigin, origin))
        return false;
    if (!std::isfinite(origin.x) || !std::isfinite(origin.y) || !std::isfinite(origin.z))
        return false;
    if (std::fabs(origin.x) > 16384.f || std::fabs(origin.y) > 16384.f || std::fabs(origin.z) > 16384.f)
        return false;

    if (g_pass == 1)
        return true;

    float reference[3]{};
    const uintptr_t viewAngles = viewAnglesAddress.load(std::memory_order_acquire);
    if (viewAngles && local_memory::Read(viewAngles, reference, sizeof(reference))) {
        if (!AngleNear(angles[0], reference[0], 10.f))
            return false;
        if (!AngleNear(angles[1], reference[1], 10.f))
            return false;
    }
    return true;
}

void ApplyThirdPerson(uintptr_t setup) {
    float angles[3]{};
    if (!Read(setup + kSetupAngles, angles))
        return;
    if (!std::isfinite(angles[0]) || !std::isfinite(angles[1]))
        return;

    Vec3 origin{};
    if (!Read(setup + kSetupOrigin, origin))
        return;
    if (!std::isfinite(origin.x) || !std::isfinite(origin.y) || !std::isfinite(origin.z))
        return;

    constexpr float deg = 3.14159265358979323846f / 180.f;
    const float cp = std::cos(angles[0] * deg), sp = std::sin(angles[0] * deg);
    const float cy = std::cos(angles[1] * deg), sy = std::sin(angles[1] * deg);
    const float distance = thirdDistance.load(std::memory_order_relaxed);

    // forward = (cp*cy, cp*sy, -sp); camera = origin - forward*distance
    Vec3 camera{origin.x - cp * cy * distance, origin.y - cp * sy * distance, origin.z + sp * distance};

    if (!local_memory::Write(setup + kSetupOrigin, &camera, sizeof(camera))) {
        status = "Camera: setup origin write failed";
        return;
    }
    thirdLive.store(true, std::memory_order_relaxed);
    status = "Camera: third person active";

    static std::atomic<int> trace{0};
    if (trace.fetch_add(1, std::memory_order_relaxed) < 3) {
        char line[224];
        std::snprintf(line, sizeof(line), "apply angles=(%.1f,%.1f) origin=(%.1f,%.1f,%.1f) cam=(%.1f,%.1f,%.1f)\n",
                      angles[0], angles[1], origin.x, origin.y, origin.z, camera.x, camera.y, camera.z);
        LogRaw(line);
    }
}

// ---------------------------------------------------------------------------
// hook
// ---------------------------------------------------------------------------
void __fastcall OverrideView(void* self, void* setup, std::uint64_t arg3, std::uint64_t arg4, unsigned long arg5) {
    rage::ApplyViewSetupRecoil(reinterpret_cast<uintptr_t>(setup));
    if (!originalView)
        return;
    originalView(self, setup, arg3, arg4, arg5);
    if (stopping.load(std::memory_order_acquire) || !setup)
        return;
    if (runtime_diagnostics::Bypassed())
        return;

    const uintptr_t setupAddress = reinterpret_cast<uintptr_t>(setup);
    const unsigned calls = hookCalls.fetch_add(1, std::memory_order_relaxed) + 1;
    lastHookCall.store(GetTickCount64(), std::memory_order_relaxed);

    if (!setupLocked.load(std::memory_order_acquire)) {
        if (ValidateSetup(setupAddress)) {
            setupLocked.store(true, std::memory_order_release);
            g_lockedPass = g_pass;
            float fov = 0.f;
            Read(setupAddress + kSetupFov, fov);
            char line[128];
            std::snprintf(line, sizeof(line), "LOCKED pass=%d call=%u fov=%.2f\n", g_pass, calls, (double)fov);
            LogRaw(line);
        } else {
            candidateRejected.store(true, std::memory_order_release);
            float fov = 0.f, angles[3]{};
            Read(setupAddress + kSetupFov, fov);
            Read(setupAddress + kSetupAngles, angles);
            char line[176];
            std::snprintf(line, sizeof(line), "reject pass=%d fov=%.2f ang=(%.1f,%.1f)\n", g_pass, (double)fov,
                          (double)angles[0], (double)angles[1]);
            LogRaw(line);
        }
        return;
    }

    if (!thirdEnabled.load(std::memory_order_relaxed))
        return;

    const auto offsets = runtime_offsets::Current();
    if (offsets) {
        if (AliveState(*offsets) == 0)
            return;
        if (ScopedState(*offsets) == 1 && !overrideScope.load(std::memory_order_relaxed))
            return;
    }
    ApplyThirdPerson(setupAddress);
}

float __fastcall GetRenderFov(uintptr_t camera) {
    const float gameFov = originalFov ? originalFov(camera) : 90.f;
    if (stopping || !fovEnabled || runtime_diagnostics::Bypassed() || !std::isfinite(gameFov) || gameFov < 1.f ||
        gameFov > 179.f)
        return gameFov;
    const auto offsets = runtime_offsets::Current();
    if (!offsets || offsets->build != boundBuild || offsets->client != boundClient ||
        boundClient != reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll")) || (ScopedState(*offsets) == 1 && !overrideScope.load(std::memory_order_relaxed)))
        return gameFov;
    return requestedFov.load(std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------
// install / probe
// ---------------------------------------------------------------------------
bool KnownLegacyCamera(int build) {
    return build == build_compatibility::schemaLayoutBuild || build == 14197 ||
           build == build_compatibility::novemberUpdateBuild;
}

bool SupportedBuild(const runtime_offsets::Snapshot& offsets) {
    return KnownLegacyCamera(offsets.build) || offsets.build == build_compatibility::movementGatherBuild;
}

bool InstallFov() {
    const auto target =
        M::FindPattern("client.dll", "40 53 48 83 EC ? 48 8B D9 E8 ? ? ? ? 48 85 C0 74 ? 48 8B C8 48 83 C4");
    if (!target) {
        status = "Camera: GetRenderFov signature missing or ambiguous";
        return false;
    }
    fovHookAddress = target;
    if (MH_CreateHook(target, reinterpret_cast<void*>(GetRenderFov), reinterpret_cast<void**>(&originalFov)) != MH_OK) {
        status = "Camera: FOV hook creation failed";
        return false;
    }
    if (MH_EnableHook(target) != MH_OK) {
        MH_RemoveHook(target);
        status = "Camera: FOV hook activation failed";
        return false;
    }
    fovInstalled = true;
    return true;
}

void RemoveProbe() {
    if (!g_probeInstalled || !viewHookAddress)
        return;
    MH_DisableHook(viewHookAddress);
    MH_RemoveHook(viewHookAddress);
    viewHookAddress = nullptr;
    originalView = nullptr;
    g_probeInstalled = false;
    viewInstalled = false;
}

void ProbeTick(uintptr_t base) {
    const ULONGLONG now = GetTickCount64();
    if (!g_built)
        BuildCandidates(base);

    if (setupLocked.load(std::memory_order_acquire)) {
        const unsigned long long last = lastHookCall.load(std::memory_order_relaxed);
        // A pass 0 lock is already proven by the struct itself (+0x498 in range,
        // +0x4B8 matching dwViewAngles), so silence means "not rendering" (alt-tab),
        // not "wrong function". Only a loose lock may ever be reconsidered.
        if (g_lockedPass > 0 && last != 0 && now > last && (now - last) > 15000) {
            char line[128];
            std::snprintf(line, sizeof(line), "unlock: silent %llu ms rva=0x%llX\n",
                          (unsigned long long)(now - last),
                          (unsigned long long)((uintptr_t)viewHookAddress - base));
            LogRaw(line);
            setupLocked.store(false, std::memory_order_release);
            g_lockedPass = 0;
            lastHookCall.store(0, std::memory_order_relaxed);
            RemoveProbe();
            ++g_candidateIndex;
            g_nextProbe = now + 50;
            return;
        }
        if (!thirdLive.load(std::memory_order_relaxed))
            status = fovInstalled && fovEnabled ? "Camera: FOV and third person ready" : "Camera: third person ready";
        return;
    }

    if (g_probeInstalled) {
        if (candidateRejected.load(std::memory_order_acquire)) {
            candidateRejected.store(false, std::memory_order_release);
            RemoveProbe();
            ++g_candidateIndex;
            g_nextProbe = now + 30;
            return;
        }
        if (now < g_probeDeadline)
            return;
        char line[128];
        std::snprintf(line, sizeof(line), "probe idx=%llu rva=0x%llX calls=%u timeout\n",
                      (unsigned long long)g_candidateIndex, (unsigned long long)((uintptr_t)viewHookAddress - base),
                      hookCalls.load());
        LogRaw(line);
        RemoveProbe();
        ++g_candidateIndex;
        g_nextProbe = now + 30;
        return;
    }

    if (now < g_nextProbe)
        return;
    g_nextProbe = now + 50;

    if (g_candidateIndex >= g_candidates.size()) {
        if (g_pass < 2) {
            ++g_pass;
            g_candidateIndex = 0;
            char line[48];
            std::snprintf(line, sizeof(line), "pass=%d\n", g_pass);
            LogRaw(line);
            return;
        }
        char line[112];
        std::snprintf(line, sizeof(line), "exhausted candidates=%llu\n", (unsigned long long)g_candidates.size());
        LogRaw(line);
        status = "Camera: no view function accepted a setup";
        g_pass = 0;
        g_candidateIndex = 0;
        g_nextProbe = now + 20000;
        return;
    }

    const uintptr_t target = g_candidates[g_candidateIndex].address;
    unsigned char prologue[16]{};
    local_memory::Read(target, prologue, sizeof(prologue));

    hookCalls.store(0, std::memory_order_relaxed);
    candidateRejected.store(false, std::memory_order_release);
    if (MH_CreateHook(reinterpret_cast<void*>(target), reinterpret_cast<void*>(OverrideView),
                      reinterpret_cast<void**>(&originalView)) != MH_OK) {
        ++g_candidateIndex;
        return;
    }
    if (MH_EnableHook(reinterpret_cast<void*>(target)) != MH_OK) {
        MH_RemoveHook(reinterpret_cast<void*>(target));
        originalView = nullptr;
        ++g_candidateIndex;
        return;
    }
    viewHookAddress = reinterpret_cast<void*>(target);
    viewInstalled = true;
    g_probeInstalled = true;
    g_probeDeadline = now + 1200;
    lastHookCall.store(0, std::memory_order_relaxed);

    {
        char line[224];
        int written = std::snprintf(line, sizeof(line),
                                    "probe idx=%llu rva=0x%llX score=%d pro:", (unsigned long long)g_candidateIndex,
                                    (unsigned long long)(target - base), g_candidates[g_candidateIndex].score);
        for (int i = 0; i < 16 && written < (int)sizeof(line) - 4; ++i)
            written += std::snprintf(line + written, sizeof(line) - written, " %02X", prologue[i]);
        std::snprintf(line + written, sizeof(line) - written, "\n");
        LogRaw(line);
    }
}
} // namespace

inline void SetOptions(bool fov, float degrees, bool third) {
    requestedFov = std::isfinite(degrees) ? std::clamp(degrees, 20.f, 160.f) : 90.f;
    fovEnabled = fov;
    thirdEnabled = third;
    if (!third)
        thirdLive.store(false, std::memory_order_relaxed);
}
inline void SetThirdPersonDistance(float units) {
    if (std::isfinite(units))
        thirdDistance = std::clamp(units, 20.f, 400.f);
}
inline void SetToggleKey(int key) { toggleKey.store(key, std::memory_order_relaxed); }
inline int ToggleKey() { return toggleKey.load(std::memory_order_relaxed); }
inline void SetScopeKey(int key) { scopeKey.store(key, std::memory_order_relaxed); }
inline int ScopeKey() { return scopeKey.load(std::memory_order_relaxed); }
inline void SetOverrideScope(bool on) { overrideScope.store(on, std::memory_order_relaxed); }
inline bool OverrideScope() { return overrideScope.load(std::memory_order_relaxed); }

inline const char* Status() {
    return status.load(std::memory_order_relaxed);
}

inline void Maintain() {
    static bool camKeyDown = false;
    const bool camKey = (GetAsyncKeyState(VK_F7) & 0x8000) != 0;
    if (camKey && !camKeyDown) {
        const bool fovNow = fovEnabled.load(std::memory_order_relaxed);
        const float degNow = requestedFov.load(std::memory_order_relaxed);
        if (thirdEnabled.load(std::memory_order_relaxed)) {
            SetOptions(fovNow, degNow, false);
            status = "Camera: third person off";
        } else {
            SetOptions(fovNow, degNow, true);
            status = "Camera: third person starting";
        }
    }
    camKeyDown = camKey;

    if (stopping || (!fovEnabled && !thirdEnabled))
        return;

    const auto offsets = runtime_offsets::Current();
    if (!offsets || !offsets->client ||
        offsets->client != reinterpret_cast<uintptr_t>(GetModuleHandleW(L"client.dll")) || !SupportedBuild(*offsets) ||
        !offsets->globals.count("dwLocalPlayerPawn")) {
        status = "Camera: waiting for supported build and schema";
        return;
    }
    boundClient = offsets->client;
    boundBuild = offsets->build;

    if (!viewAnglesAddress.load(std::memory_order_acquire)) {
        const auto angles = offsets->globals.find("dwViewAngles");
        viewAnglesAddress.store(offsets->client + (angles != offsets->globals.end() ? angles->second : kViewAnglesRva),
                                std::memory_order_release);
    }

    if (fovEnabled && !fovInstalled) {
        const ULONGLONG now = GetTickCount64();
        if (now >= nextCameraAttempt) {
            nextCameraAttempt = now + 5000;
            InstallFov();
        }
    }

    if (!thirdEnabled)
        return;
    ProbeTick(offsets->client);
}

inline bool Stop() {
    stopping = true;
    RemoveProbe();
    const MH_STATUS fov = fovInstalled ? MH_DisableHook(fovHookAddress) : MH_OK;
    return fov == MH_OK || fov == MH_ERROR_DISABLED;
}
} // namespace camera_runtime
