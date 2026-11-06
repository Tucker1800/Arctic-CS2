#pragma once
#include <string>
#include <cstdint>
namespace skin_runtime {
    struct CurrentItem {
        bool valid = false;
        std::uint16_t definition = 0;
        int paintKit = 0, seed = 0;
        float wear = 0;
        bool statTrak = false;
        std::string name;

    };

    // Cached snapshot of the locally held item.
    // Pure read: schedules no work, so it is safe to poll from the render thread.
    // Call RequestInspect() when the value is actually wanted; the game thread
    // refreshes the snapshot on its next tick and bumps CurrentVersion().
    CurrentItem Current();

    // Monotonic counter, incremented whenever the snapshot is rewritten. Poll this
    // first and only call Current() when it moved, to avoid a lock and a string
    // copy per frame.
    std::uint64_t CurrentVersion();

    std::uint64_t CurrentVersion();
    std::uint32_t ApplyExamined();
    std::uint32_t ApplyChosen();

    // Schedules one capture of the held weapon on the game thread. Idempotent and
    // cheap; call it on menu open, on a weapon change, and after a finish applies.
    void RequestInspect();

    std::uint16_t DefinitionIndex(const std::string& id);
    enum class Action { Add, Remove, Select, Clear, MusicAdd, MusicRemove };
    struct ItemRequest {
        Action action = Action::Add;
        std::string weaponId, skinId, name;
        int paintKit = 0, seed = 0, rarity = 1;
        int musicKit = 0; // Music-kit attribute ID (not item definition index).
        float wear = .07f;
        bool statTrak = false, equip = false;
        int team = 2;
    };
    inline void (*submit)(ItemRequest) = nullptr;
    inline std::string(*statusProvider)() = nullptr;
    void Queue(ItemRequest request);
    void Update();
    void BindCallbacks();
    bool Stop();
    std::string Status();

    // Same change-detection for the status line. Both providers are polled from the
    // render thread; check the version before taking the copy.
    std::uint64_t StatusVersion();
}