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
loaded game and publishes an immutable snapshot of the detected build and its
resolved globals/schema fields. The worker checks once per second; successful
scans are cached by module identity and revalidated every 30 seconds, while
incomplete scans retry automatically.
ESP and aiming consume the current snapshot and validate the entity layout.
Missing optional fields disable only their dependent display items.

This is runtime discovery, not an online signature updater. Signatures are
embedded from `Runtime-Offsets.json`; changed signatures still require a new
configuration and build. Movement input, camera hooks, native skins, and the
Night Mode frame hook retain verified-build checks wherever they still use
fixed addresses or native structures. Do not remove those checks merely because
schema discovery succeeded. Resolver diagnostics are written to
`%TEMP%/Arctic-offsets.txt` when resolution results change.

## Menu controls

For new menu features, follow the neighbouring panels in `menu/Base_Menu.cpp`.
Use the shared controls in `menu/ArcticUiControls.hpp` for dropdowns, toggles,
and sliders, and take colours from `menu/MenuTheme.hpp`.
