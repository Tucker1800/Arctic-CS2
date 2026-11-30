#include "src/visuals/environment/NightMode.hpp"
#include "src/memory/LocalMemory.hpp"
#include "src/memory/RuntimeOffsets.hpp"
#include "src/runtime/XorStr.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <map>
#include <set>

namespace {
    std::atomic<bool> enabled{ false };
    std::atomic<float> exposure{ 0.18f };
    std::atomic<int> state{ 0 };
    std::atomic<int> activeVolumes{ 0 };
    std::atomic<bool> pendingRestore{ false };

    constexpr XorArr<sizeof("C_BasePlayerPawn::m_pCameraServices"), 'a'> kCamera{ "C_BasePlayerPawn::m_pCameraServices" };
    constexpr XorArr<sizeof("CPlayer_CameraServices::m_PostProcessingVolumes"), 'b'> kVector{ "CPlayer_CameraServices::m_PostProcessingVolumes" };
    constexpr XorArr<sizeof("C_PostProcessingVolume::m_flMinExposure"), 'c'> kMin{ "C_PostProcessingVolume::m_flMinExposure" };
    constexpr XorArr<sizeof("C_PostProcessingVolume::m_flMaxExposure"), 'd'> kMax{ "C_PostProcessingVolume::m_flMaxExposure" };
    constexpr XorArr<sizeof("C_PostProcessingVolume::m_bExposureControl"), 'e'> kControl{ "C_PostProcessingVolume::m_bExposureControl" };
    constexpr XorArr<sizeof("CPlayer_CameraServices::m_flAutoExposureMin"), 'q'> kAutoMin{ "CPlayer_CameraServices::m_flAutoExposureMin" };
    constexpr XorArr<sizeof("CPlayer_CameraServices::m_flAutoExposureMax"), 'r'> kAutoMax{ "CPlayer_CameraServices::m_flAutoExposureMax" };
    constexpr XorArr<sizeof("CPlayer_CameraServices::m_flExposureFadeSpeedUp"), 's'> kFadeUp{ "CPlayer_CameraServices::m_flExposureFadeSpeedUp" };
    constexpr XorArr<sizeof("CPlayer_CameraServices::m_flExposureFadeSpeedDown"), 't'> kFadeDown{ "CPlayer_CameraServices::m_flExposureFadeSpeedDown" };
    constexpr XorArr<sizeof("dwLocalPlayerPawn"), 'f'> kLocalPawn{ "dwLocalPlayerPawn" };
    constexpr XorArr<sizeof("dwEntityList"), 'g'> kEntityList{ "dwEntityList" };

    constexpr XorArr<sizeof("Night Mode off"), 'h'> kStOff{ "Night Mode off" };
    constexpr XorArr<sizeof("Night Mode: waiting for camera exposure schema"), 'i'> kStSchema{ "Night Mode: waiting for camera exposure schema" };
    constexpr XorArr<sizeof("Night Mode: waiting for local player/camera"), 'j'> kStPlayer{ "Night Mode: waiting for local player/camera" };
    constexpr XorArr<sizeof("Night Mode: no post-processing volumes on this map"), 'k'> kStNone{ "Night Mode: no post-processing volumes on this map" };
    constexpr XorArr<sizeof("Night Mode active"), 'l'> kStActive{ "Night Mode active" };
    constexpr XorArr<sizeof("Night Mode active (camera fallback)"), 'u'> kStCamera{ "Night Mode active (camera fallback)" };
    constexpr XorArr<sizeof("Night Mode: volume write failed"), 'm'> kStWrite{ "Night Mode: volume write failed" };
    constexpr XorArr<sizeof("Night Mode: original values could not all be restored"), 'n'> kStRestore{ "Night Mode: original values could not all be restored" };
    constexpr XorArr<sizeof("Night Mode: unsupported client build"), 'o'> kStBuild{ "Night Mode: unsupported client build" };
    constexpr XorArr<sizeof("Night Mode: waiting"), 'p'> kStWaiting{ "Night Mode: waiting" };

    template <class A>
    const char* Lit(const A& a) {
        static char buffer[sizeof(a.d)];
        Dec(a, buffer);
        return buffer;
    }

    // Hold a volume for a few ticks after it leaves the camera before
    // restoring. Vector reallocation and count hiccups would otherwise
    // un-apply and re-apply the effect within consecutive frames.
    constexpr int kGraceTicks = 20;
    constexpr float kFadeBoost = 8.f;

    // Only accessed on the existing FrameStageNotify game thread.
    struct Original {
        uintptr_t entity = 0;
        float minimum = 0.f, maximum = 0.f;
        std::uint8_t control = 0;
        float appliedMin = -1.f, appliedMax = -1.f;
        std::uint8_t appliedControl = 0xff;
        int absent = 0;
    };
    std::map<std::uint32_t, Original> originals;

    // Camera-level fallback. Used where no post-processing volume covers the
    // player, which is most open ground on most maps.
    struct CameraState {
        bool valid = false;
        uintptr_t camera = 0;
        float minimum = 0.f, maximum = 0.f;
        float fadeUp = 0.f, fadeDown = 0.f;
        float appliedMin = -1.f, appliedMax = -1.f;
        bool faded = false;
    };
    CameraState cameraState;

    template<typename T> bool Read(uintptr_t address, T& value) {
        return address >= 0x10000 && local_memory::Read(address, &value, sizeof(value));
    }
    template<typename T> bool Write(uintptr_t address, const T& value) {
        return address >= 0x10000 && local_memory::Write(address, &value, sizeof(value));
    }

    struct Bindings {
        uintptr_t pawn = 0, list = 0;
        uintptr_t camera = 0, vector = 0, min = 0, max = 0, control = 0;
        uintptr_t autoMin = 0, autoMax = 0, fadeUp = 0, fadeDown = 0;
    };
    bool Fields(const runtime_offsets::Snapshot& snapshot, Bindings& binding) {
        if (!build_compatibility::SupportsNightMode(snapshot.build)) {
            state = 7;
            return false;
        }
        char nCamera[sizeof(kCamera.d)], nVector[sizeof(kVector.d)], nMin[sizeof(kMin.d)];
        char nMax[sizeof(kMax.d)], nControl[sizeof(kControl.d)];
        Dec(kCamera, nCamera);
        Dec(kVector, nVector);
        Dec(kMin, nMin);
        Dec(kMax, nMax);
        Dec(kControl, nControl);

        const char* const names[] = { nCamera, nVector, nMin, nMax, nControl };
        uintptr_t* const fields[] = { &binding.camera,&binding.vector,&binding.min,&binding.max,&binding.control };
        for (unsigned i = 0;i < 5;++i) {
            const auto it = snapshot.fields.find(names[i]);
            if (it == snapshot.fields.end() || !it->second || it->second > 0x10000) {
                state = 1;
                return false;
            }
            *fields[i] = it->second;
        }
        // Camera fallback offsets are optional: a build without them still
        // works, it just loses coverage outside volumes.
        char nAutoMin[sizeof(kAutoMin.d)], nAutoMax[sizeof(kAutoMax.d)];
        char nFadeUp[sizeof(kFadeUp.d)], nFadeDown[sizeof(kFadeDown.d)];
        Dec(kAutoMin, nAutoMin);
        Dec(kAutoMax, nAutoMax);
        Dec(kFadeUp, nFadeUp);
        Dec(kFadeDown, nFadeDown);
        const std::pair<const char*, uintptr_t*> optional[] = {
            { nAutoMin, &binding.autoMin }, { nAutoMax, &binding.autoMax },
            { nFadeUp, &binding.fadeUp }, { nFadeDown, &binding.fadeDown } };
        for (const auto& entry : optional) {
            const auto it = snapshot.fields.find(entry.first);
            *entry.second = (it != snapshot.fields.end() && it->second <= 0x10000) ? it->second : 0;
        }
        char nPawn[sizeof(kLocalPawn.d)], nList[sizeof(kEntityList.d)];
        Dec(kLocalPawn, nPawn);
        Dec(kEntityList, nList);
        const auto pawn = snapshot.globals.find(nPawn);
        const auto list = snapshot.globals.find(nList);
        if (pawn == snapshot.globals.end() || list == snapshot.globals.end() ||
            !snapshot.client || !pawn->second || !list->second) {
            state = 1;
            return false;
        }
        if (!Read(snapshot.client + pawn->second, binding.pawn) ||
            !Read(snapshot.client + list->second, binding.list) ||
            !binding.list || !binding.pawn) {
            state = 2;
            return false;
        }
        return true;
    }
    uintptr_t Resolve(uintptr_t list, std::uint32_t handle) {
        if (!list || !handle || handle == 0xffffffffu)return 0;
        const unsigned index = handle & 0x7fffu;
        uintptr_t chunk = 0, entity = 0;
        if (Read(list + 16 + 8 * (index >> 9), chunk) && chunk)
            Read(chunk + 112 * (index & 511), entity);
        return entity;
    }

    // Scale the authored range rather than replacing it. Collapsing min to max
    // discards the map's contrast; keeping the ratio keeps shadows and
    // highlights distinguishable at any brightness.
    void Scaled(float originalMin, float originalMax, float scale, float& outMin, float& outMax) {
        const float ratio = originalMax > 1e-4f ? std::clamp(originalMin / originalMax, 0.f, 1.f) : 1.f;
        outMax = std::max(0.02f, originalMax * scale);
        outMin = std::min(outMax, outMax * ratio);
    }

    bool Restore(uintptr_t list, const Bindings& fields,
        std::uint32_t handle, const Original& saved) {
        const uintptr_t entity = Resolve(list, handle);
        if (entity != saved.entity)return true; // Old entity is gone.
        return Write(entity + fields.min, saved.minimum) &&
            Write(entity + fields.max, saved.maximum) &&
            Write(entity + fields.control, saved.control);
    }
    bool RestoreRemaining(const Bindings& fields,
        const std::set<std::uint32_t>* keep = nullptr) {
        bool failed = false;
        for (auto it = originals.begin();it != originals.end();) {
            if (keep && keep->count(it->first)) { ++it;continue; }
            // Unseen but still inside the grace window: leave it applied.
            if (keep && it->second.absent <= kGraceTicks) { ++it->second.absent;continue; }
            if (Restore(fields.list, fields, it->first, it->second))it = originals.erase(it);
            else { failed = true;++it; }
        }
        pendingRestore = !originals.empty();
        if (failed)state = 6;
        return !failed;
    }

    bool RestoreCamera(const Bindings& fields) {
        if (!cameraState.valid)return true;
        bool ok = true;
        if (fields.autoMin && cameraState.appliedMin >= 0.f)
            ok = Write(cameraState.camera + fields.autoMin, cameraState.minimum) && ok;
        if (fields.autoMax && cameraState.appliedMax >= 0.f)
            ok = Write(cameraState.camera + fields.autoMax, cameraState.maximum) && ok;
        if (cameraState.faded) {
            if (fields.fadeUp) ok = Write(cameraState.camera + fields.fadeUp, cameraState.fadeUp) && ok;
            if (fields.fadeDown) ok = Write(cameraState.camera + fields.fadeDown, cameraState.fadeDown) && ok;
        }
        cameraState = CameraState{};
        if (!ok)state = 6;
        return ok;
    }

    // Fallback for open ground: narrow the camera's own auto-exposure range
    // so the effect still applies where no volume covers the player.
    bool ApplyCamera(const Bindings& fields, uintptr_t camera, float scale) {
        if (!fields.autoMin || !fields.autoMax)return false;
        if (!cameraState.valid || cameraState.camera != camera) {
            RestoreCamera(fields);
            CameraState fresh;
            fresh.camera = camera;
            if (!Read(camera + fields.autoMin, fresh.minimum) ||
                !Read(camera + fields.autoMax, fresh.maximum) ||
                !std::isfinite(fresh.minimum) || !std::isfinite(fresh.maximum) ||
                fresh.minimum < 0.f || fresh.maximum < 0.f) return false;
            if (fields.fadeUp) Read(camera + fields.fadeUp, fresh.fadeUp);
            if (fields.fadeDown) Read(camera + fields.fadeDown, fresh.fadeDown);
            cameraState = fresh;
        }
        float targetMin, targetMax;
        Scaled(cameraState.minimum, cameraState.maximum, scale, targetMin, targetMax);
        if (targetMin != cameraState.appliedMin) {
            if (!Write(camera + fields.autoMin, targetMin))return false;
            cameraState.appliedMin = targetMin;
        }
        if (targetMax != cameraState.appliedMax) {
            if (!Write(camera + fields.autoMax, targetMax))return false;
            cameraState.appliedMax = targetMax;
        }
        if (!cameraState.faded && fields.fadeUp && fields.fadeDown) {
            // Crossing a boundary otherwise fades for a second or more.
            if (Write(camera + fields.fadeUp, kFadeBoost) && Write(camera + fields.fadeDown, kFadeBoost))
                cameraState.faded = true;
        }
        return true;
    }
} // namespace

namespace night_mode {
    void Configure(bool on, float value) {
        if (!std::isfinite(value))value = 0.18f;
        exposure.store(std::clamp(value, 0.05f, 0.8f), std::memory_order_relaxed);
        enabled.store(on, std::memory_order_release);
    }
    bool Enabled() { return enabled.load(std::memory_order_acquire); }
    bool NeedsTick() { return Enabled() || pendingRestore.load(std::memory_order_acquire); }
    int ActiveVolumes() { return activeVolumes.load(std::memory_order_relaxed); }
    const char* Status() {
        switch (state.load(std::memory_order_relaxed)) {
        case 0:return Lit(kStOff);
        case 1:return Lit(kStSchema);
        case 2:return Lit(kStPlayer);
        case 3:return Lit(kStNone);
        case 4:return Lit(kStActive);
        case 5:return Lit(kStWrite);
        case 6:return Lit(kStRestore);
        case 7:return Lit(kStBuild);
        case 8:return Lit(kStCamera);
        default:return Lit(kStWaiting);
        }
    }
    void TickGameThread() {
        const bool on = Enabled();
        if (!on && originals.empty() && !cameraState.valid) {
            activeVolumes = 0; pendingRestore = false; state = 0;
            return;
        }
        const auto snapshot = runtime_offsets::Current();
        if (!snapshot) { state = 1;return; }
        Bindings fields;
        if (!Fields(*snapshot, fields))return;

        if (!on) {
            RestoreRemaining(fields);
            RestoreCamera(fields);
            activeVolumes = 0;
            if (originals.empty() && !cameraState.valid)state = 0;
            return;
        }

        uintptr_t camera = 0;
        if (!Read(fields.pawn + fields.camera, camera) || !camera) {
            state = 2;
            return;
        }
        // C_NetworkUtlVectorBase<CHandle<C_PostProcessingVolume>>:
        // int32 m_Size at +0, pointer at +8, capacity at +16.
        const uintptr_t vector = camera + fields.vector;
        std::int32_t count = 0, capacity = 0;
        uintptr_t memory = 0;
        if (!Read(vector, count) || !Read(vector + 8, memory) ||
            !Read(vector + 16, capacity) || count < 0 || count>64 ||
            capacity < count || capacity>1024 || (count && !memory)) {
            state = 3;
            return;
        }
        const float value = exposure.load(std::memory_order_relaxed);
        // 0.55 is roughly a normal CS2 auto-exposure ceiling, so the slider
        // reads as a fraction of stock rather than an opaque absolute.
        const float scale = std::clamp(value / 0.55f, 0.02f, 1.f);

        std::set<std::uint32_t> seen;
        int modified = 0;
        bool failed = false;
        for (int i = 0;i < count;++i) {
            std::uint32_t handle = 0;
            if (!Read(memory + 4u * static_cast<unsigned>(i), handle)) { failed = true;continue; }
            const uintptr_t entity = Resolve(fields.list, handle);
            if (!entity)continue;
            seen.insert(handle);
            auto existing = originals.find(handle);
            if (existing != originals.end() && existing->second.entity != entity)
                existing = originals.erase(existing); // Entity was replaced.

            if (existing == originals.end()) {
                Original saved;
                saved.entity = entity;
                if (!Read(entity + fields.min, saved.minimum) ||
                    !Read(entity + fields.max, saved.maximum) ||
                    !Read(entity + fields.control, saved.control) ||
                    !std::isfinite(saved.minimum) || !std::isfinite(saved.maximum) ||
                    saved.minimum < 0.f || saved.minimum>1000.f ||
                    saved.maximum < 0.f || saved.maximum>1000.f ||
                    saved.control > 1) {
                    failed = true;
                    continue;
                }
                existing = originals.emplace(handle, saved).first;
            }
            existing->second.absent = 0;

            float targetMin, targetMax;
            Scaled(existing->second.minimum, existing->second.maximum, scale, targetMin, targetMax);
            // Exposure control off means min/max are ignored by the engine.
            const std::uint8_t forced = 1;
            if (existing->second.appliedMin == targetMin &&
                existing->second.appliedMax == targetMax &&
                existing->second.appliedControl == forced) {
                ++modified;
                continue;
            }
            if (Write(entity + fields.min, targetMin) &&
                Write(entity + fields.max, targetMax) &&
                Write(entity + fields.control, forced)) {
                existing->second.appliedMin = targetMin;
                existing->second.appliedMax = targetMax;
                existing->second.appliedControl = forced;
                ++modified;
            }
            else {
                failed = true;
                if (Restore(fields.list, fields, handle, existing->second))
                    originals.erase(existing);
            }
        }
        // Restore volumes that left the player's camera, with a short grace so
        // a transient drop in the vector does not un-apply the effect.
        const bool restored = RestoreRemaining(fields, &seen);
        bool cameraOk = true;
        if (!modified) {
            cameraOk = ApplyCamera(fields, camera, scale);
            if (!cameraOk) state = 3;
        }
        else if (cameraState.valid) {
            RestoreCamera(fields);
        }
        activeVolumes = modified;
        if (failed)state = 5;
        else if (!restored || !cameraOk)state = 6;
        else state = modified ? 4 : 8;
    }
    void RestoreGameThread() {
        enabled = false;
        TickGameThread();
    }
} // namespace night_mode