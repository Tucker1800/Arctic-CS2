# Source layout

- `menu/`: menu rendering, shared controls, Skin Changer UI, visual styles and shared menu state.
- `settings/Settings.hpp`: public config and Settings panel interface.
- `settings/Settings.cpp`: JSON serialization and validation, config files, defaults, clipboard actions, delete and Settings panel rendering.

`CArcticMenu.cpp` remains the host adapter. Both the Mac preview and Windows DLL compile the same menu and settings modules. Existing JSON keys and Documents/Arctic storage remain compatible.

Gameplay/runtime and image-loading files remain at the repository root. Generated catalogue data stays in `catalogue/`, artwork in `assets/`, platform previews in `preview/`, and checks in `tests/`.
