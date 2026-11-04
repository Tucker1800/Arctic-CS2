# Source layout

The same feature groups appear under Solution Explorer in Visual Studio and
under this directory on disk.

- `runtime/` and `memory/` contain DLL startup, input, screenshots, and offsets.
- `visuals/` contains ESP, chams, and environment rendering. Grenade prediction,
  trails, and collision live in `grenades/`.
- `aim/`, `movement/`, `skins/`, and `misc/` contain their feature logic.
- `menu/` and `settings/` contain the shared interface and profile configuration.
- `catalogue/` contains image loading and downloads. Generated catalogue data
  and artwork live in the root `catalogue/` and `assets/` directories.
- `game-state/` contains game-state integration and its HUD.
- `resources/` contains the font resource and icon definitions.
- `legacy-host/` contains the previous standalone host and its window tracker,
  which the internal runtime also uses.

Build compatibility lives in `memory/BuildCompatibility.hpp`. It records the
supported layouts and their shared fallback offsets. `RuntimeOffsets` scans the
loaded game and publishes the detected build with its resolved offsets. When a
game update keeps a layout compatible, update its build entry there after
verification. If a layout, signature, or native entry point changed, update
that binding before enabling the new build.

## Menu controls

For new menu features, follow the neighbouring panels in `menu/Base_Menu.cpp`.
Use the shared controls in `menu/ArcticUiControls.hpp` for dropdowns, toggles,
and sliders, and take colours from `menu/MenuTheme.hpp`.
