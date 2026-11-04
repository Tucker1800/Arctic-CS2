# Arctic CS2 — external Windows application

Updated **from Arctic-CS2-V4-Border-and-UI-Fix.zip**, retaining its solution,
project, bundled ImGui, five-tab navigation and Permafrost-inspired drawing.
Windows 10/11 x64, desktop composition, DirectX 11, CS2 borderless/windowed mode.
Exclusive fullscreen is not supported by this desktop overlay.

## Build

Install Visual Studio 2022 **Desktop development with C++**, MSVC v143 and a
Windows 10/11 SDK. Run `Build-X64.cmd`, or open `Arctic-CS2-External.sln` and
Rebuild `Release | x64`. Output: `x64/Release/ArcticCS2Overlay.exe`.
For Debug, select `Debug | x64` in Visual Studio.
An x64 cross-compiled candidate is included at `bin/ArcticCS2Overlay-crossbuilt.exe`;
it has not been run here and is not an MSVC build.

CMake with MSVC: `cmake -S . -B build -A x64`, then
`cmake --build build --config Release`.
All source dependencies are included; no package download is needed to build.

## Run and controls

Start Arctic before or after CS2. It waits and rediscovers the visible `SDL_app`
window whose title contains `Counter-Strike 2` once per second. Detection uses
window metadata only. It does not open the game process.

- **Insert:** toggle menu; keyboard and mouse belong to the overlay while open.
  Global hotkey conflicts use a foreground-scoped key polling fallback.
- **Ctrl+K:** menu search. **F9:** capture the application's menu to PNG in
  `Screenshots` beside the executable (folder must be writable).
- **Settings:** save/reload, accent/custom colour, opacity, animation, GSI export,
  exit. Closing the menu and normal exit also save configuration.
- **Tray icon → right-click → Exit Arctic:** exit even when CS2 is closed.
- **Alt+Tab:** overlay hides when another app is foreground. Restoring CS2 restores
  the overlay; minimisation hides it. Closing/restarting CS2 does not exit Arctic.
- Without CS2, Insert opens a standalone configuration menu at desktop coordinates.
  Start CS2 and its client bounds take over automatically.

One instance per Windows session is enforced. No administrator permissions needed.

## GSI setup

1. Run Arctic. Open **Settings → Export GSI config**.
2. Open `%LOCALAPPDATA%\ArcticCS2`. Copy `gamestate_integration_arctic.cfg` to
   your CS2 installation's `game\csgo\cfg` directory. Typical location:
   `Steam\steamapps\common\Counter-Strike Global Offensive\game\csgo\cfg`.
3. Restart CS2. Open a match. In **Visuals / ESP**, enable **Game-state HUD**.
   Toggle player name, health/armour and map/round display as desired.
4. The receiver listens only on `127.0.0.1:3000`. Port conflicts are shown in
   Settings. The exported config and app share a generated per-user token.
   Keep the token private; after deleting it, restart Arctic and export/copy again.

GSI availability depends on the current game mode and Valve's payload. Missing
fields show unavailable (health/armour use -1 in the data model); after 15 seconds
without a valid payload, all displayed data expires. Health belongs to the
player supplied by GSI, potentially an observed player when spectating.

GSI provides telemetry, not aim control, movement automation, world-space entity
ESP or inventory changes. The retained Aimbot and Skins layouts are explicitly
disabled. Visuals and Misc contain working application controls. No gameplay
control is falsely represented as connected. No process injection, service
interaction, anti-cheat evasion, covert memory access or game input automation.

Reference: Valve Developer Community, Counter-Strike Game State Integration:
https://developer.valvesoftware.com/wiki/Counter-Strike:_Global_Offensive_Game_State_Integration
CS2 uses the `game/csgo/cfg` location; test payload availability in the target game.

## Architecture and changes

| File | Responsibility / changes |
| --- | --- |
| `src/legacy-host/Main.cpp` | Application lifecycle, hotkeys, focus, tray, deferred resizing, device recovery, waiting/reacquisition |
| `src/menu/CArcticMenu.cpp` | Existing menu preserved; real preferences/GSI display; unsupported controls disabled; resize bounds clamping |
| `AppConfig.hpp/.cpp` | Typed settings, range validation, versioned JSON, atomic replacement in LocalAppData; transient search/capture state excluded |
| `Renderer.hpp/.cpp` | Existing DX11/DirectComposition implementation and PNG capture extracted from main |
| `WindowTracker.hpp/.cpp` | Window metadata detection and physical client bounds |
| `GameState.hpp/.cpp` | Pure authenticated JSON decoding, safe missing values, packet/depth limits |
| `GsiServer.hpp/.cpp` | Bounded HTTP POST receiver, worker shutdown, snapshot locking, freshness, config export |
| `src/game-state/GameStateHud.cpp` | ImGui presentation of GSI snapshots, separate from receiver/data |
| `src/runtime/AppActions.hpp` | UI exit command consumed by application loop |
| `.vcxproj`, `CMakeLists.txt` | Register modules, v143/x64 settings, Winsock/Shell dependencies |
| `Build-X64.cmd` | Locate installed Visual Studio and rebuild Release x64 |
| `third_party/json.hpp`, `JSON-LICENSE.MIT` | Bundled nlohmann JSON 3.11.3 (MIT) |
| `tests/` | Decoder tests, headless menu smoke test, Windows HTTP integration script |

Transparency keeps the V4 DirectComposition path: premultiplied BGRA flip swap
chain, transparent `(0,0,0,0)` clear, no colour key, no layered-window opacity,
no DWM black frame extension, no opaque window background and no background
erase. The existing ImGui DX11 blend state accumulates premultiplied RGB/alpha.
The faint 1px inset design outline is retained; there is no outer black padding.
Visual confirmation on the Windows compositor remains necessary.

## Validation

See `VALIDATION.md` for checks actually run and outstanding Windows checks.
Do not interpret headless tests or cross-compilation as Visual Studio or CS2
runtime validation.
