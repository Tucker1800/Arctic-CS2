# Arctic-CS2 — Grenade helper integration

## What is ready

The supplied Rust reference was adapted into C++17 modules that compile independently:

- `grenade_prediction.h/.cpp`: throw velocity, 64 Hz trajectory simulation, bounce/reflection, per-grenade detonation rules, optional hull and five-ray fallback collision queries, output points and bounce markers.
- `grenade_lineups.h/.cpp`: capture position/angle/target, map filtering, nearest-lineup selection, load/save to an Arctic-owned file.
- `grenade_imgui.h/.cpp`: ImGui panel and map-specific markers, aim indicator and trajectory rendering.
- `grenade_tests.cpp`: focused math, simulated-collision and persistence checks.

**Not connected yet:** process/game-state capture, world-to-screen, actual CS2 collision geometry or engine `TraceShape`, and the existing Arctic menu render loop. This repository was not attached, so its exact symbols and project configuration could not be inspected.

## Where to place files

Copy the 6 implementation files into:

`%USERPROFILE%\Documents\Cheating\Arctic-CS2\src\grenades\`

The files above assume your Visual Studio project uses C++17 or later. Add the three `.cpp` files to your **existing** Visual Studio C++ project with `Project > Add > Existing Item` if the project isn't using a globbing CMake configuration. Do not overwrite your existing menu or `main.cpp`.

### Minimal integration in your existing menu/render source

At file scope in the existing menu implementation:

```cpp
#include "grenades/grenade_imgui.h"
#include <optional>

namespace gr = arctic::grenades;
static gr::LineupStore g_lineups;
static gr::PanelState g_grenade_panel;
static gr::PlayerFrame g_grenade_player;
static std::optional<gr::Trajectory> g_grenade_trajectory;

// Use the same config directory already used by Arctic.
static const char* kLineupFile = "grenade_lineups.txt";
```

During your one-time startup/config load (do not call on every frame):

```cpp
std::string error;
g_lineups.Load(kLineupFile, &error); // missing file on first launch is normal
```

In the menu's existing **Misc / Utility content** or in its own new tab, after `ImGui::NewFrame()`:

```cpp
gr::DrawGrenadePanel(g_lineups, g_grenade_panel,
                     g_grenade_player, kLineupFile);
```

In the existing overlay pass, provide a wrapper around Arctic's current world-to-screen function (replace the lambda body with the actual function and actual vector conversions):

```cpp
const gr::WorldToScreenFn project = [](gr::Vec3 world, ImVec2& screen) -> bool {
    // Example shape ONLY. Replace with your existing verified world-to-screen.
    // return arctic_w2s({world.x, world.y, world.z}, screen);
    return false;
};
gr::DrawGrenadeOverlay(g_lineups, g_grenade_panel, g_grenade_player,
                       project, g_grenade_trajectory ? &*g_grenade_trajectory : nullptr);
```

Fill `g_grenade_player` with **real, validated state**, not defaults:

```cpp
// These are field mappings, NOT invented SDK APIs:
g_grenade_player.in_game     = /* your verified in-game state */;
g_grenade_player.map         = /* current map name, e.g. de_mirage */;
g_grenade_player.position    = /* verified local player world position */;
g_grenade_player.eye_position= /* verified eye position */;
g_grenade_player.view_angles = /* verified view pitch/yaw */;
```

If your current external CS2 integration cannot supply a field legitimately, leave `in_game=false` and the Capture button stays disabled rather than saving invalid lineups.

### Trajectory predictions — supply a real collision provider

A prediction is only useful if each sweep answers **where a grenade actually collides**. You may supply either a trusted sphere/hull sweep callback or a trusted ray intersection callback. Without either, the module deliberately reports `TraceUnavailable` and suppresses the arc overlay.

```cpp
gr::CollisionProvider collisions;
// Only assign one of these after implementing against VERIFIED map geometry:
// collisions.hull = [](gr::Vec3 a, gr::Vec3 b, float radius)
//                   -> std::optional<gr::TraceResult> { ... };
// collisions.ray  = [](gr::Vec3 a, gr::Vec3 b)
//                   -> std::optional<gr::TraceResult> { ... };

if (collisions.ray || collisions.hull) {
    const gr::GrenadeKind kind = gr::GrenadeKind::Smoke;
    const float throw_strength = 1.0f; // supply real/current throw strength
    const float base_speed = gr::DefaultThrowSpeed(kind); // prefer verified weapon value
    const gr::Vec3 player_velocity = {}; // supply verified velocity for run throws
    const gr::Vec3 velocity = gr::ComputeInitialVelocity(
        g_grenade_player.view_angles, base_speed, throw_strength, player_velocity);
    const gr::Vec3 spawn = g_grenade_player.eye_position; // real grenade spawn offset varies
    auto result = gr::Simulate(spawn, velocity, kind, collisions);
    g_grenade_trajectory = result.valid() ? std::optional<gr::Trajectory>(std::move(result))
                                           : std::nullopt;
} else {
    g_grenade_trajectory.reset();
}
```

**Performance:** cache a trajectory and recompute only when the grenade type, launch angle, throw strength, position or map changes materially. The five-ray fallback may issue thousands of ray tests for one simulation. Run the expensive simulation on the appropriate game-state/update cadence rather than every render frame.

**Do not paste the Rust `TraceShape` function pointers/pattern signatures into C++**. The attached example is not a drop-in fit for an external DirectX application. Its patterns and layout sizes are build-dependent; this module deliberately does not inject code, perform memory scans, or implement wall-penetration logic. A map-geometry adapter is still needed for genuine wall/floor bounces.

## Test

From a command shell with a C++17 compiler in this directory:

```sh
g++ -std=c++17 -Wall -Wextra -Werror -pedantic grenade_prediction.cpp grenade_lineups.cpp grenade_tests.cpp -o grenade_tests
./grenade_tests
```

Windows Visual Studio: build the three implementation `.cpp` files in your existing x64 Debug target and resolve the `imgui.h` include using the include directories already used by the project's other ImGui code. The ImGui adapter was API-compiled against a stub, **not** run against the actual Arctic menu or CS2.

## Validation status

- ✅ C++17 core + lineup module built with GCC 14.2 `-Wall -Wextra -Werror -pedantic`.
- ✅ Test harness passed, including synthetic collision plane and save/load roundtrip.
- ✅ ImGui adapter compiled with a minimal API stub.
- ⏳ Actual Visual Studio project integration and in-game collision testing not possible without access to `Documents/Cheating/Arctic-CS2`.
- ⏳ Source's asserted real-game prediction accuracy is not independently verified here.
