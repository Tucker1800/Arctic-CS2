> Skin refinement: browsing and loading presets are preview-only. Apply explicitly overrides the matching weapon; Restore returns its original item. See [skin refinement](docs/SKIN-REFINEMENT.md) for build support, validation and limits.

> Windows offline asset update: fonts, preview artwork, catalogue data and original-resolution thumbnails are now embedded in the DLL; no runtime asset folders or image downloads are required. See [offline asset notes](docs/OFFLINE-ASSETS.md). Older deployment instructions below describe the previous packaging.

> Internal DLL conversion: see [INTERNAL-STATUS.md](docs/INTERNAL-STATUS.md). The documentation below describes the original external host.

The internal DLL supports [runtime offset discovery](docs/RUNTIME-OFFSETS.md)
for Misc and ESP reads. Keep `Runtime-Offsets.json` beside the built DLL.

# Arctic Windows UI integration

## Source organisation

The menu lives in `src/menu/`. Configuration storage and the Settings tab live in `src/settings/Settings.cpp`, with their public interface in `Settings.hpp`. See [source layout](src/README.md). Both the Mac preview and Windows DLL compile these shared modules.


This project combines the supplied CS2 External Win32/DX11/DirectComposition host
with the supplied Arctic five-tab Dear ImGui UI. The ESP tab includes an
experimental read-only live overlay for compatible CS2 builds. The host's existing GSI source is retained, but
the application does not start its server or render its HUD in this build.

## Build on Windows

1. Extract Arctic-Source-Mouse-Fix.zip to a writable directory.
   Extract both Arctic-Images-Part ZIPs into the SAME directory and merge the
   CS2-External-Source folders. If asked, allow folders to merge.
2. Open Arctic-CS2-External.sln in Visual Studio with Desktop development with C++
   and a Windows SDK installed.
3. Select Release / x64 and build. The supplied project retains your v145 toolset.
   If your installation uses another toolset, retarget the project first.
   Alternatively, run Build-X64.cmd with the matching Visual Studio installed.
4. Launch x64/Release/ArcticCS2Overlay.exe. Press Insert to show/hide the menu.
   F9 captures the menu into Screenshots beside the executable.
   The minimize button restores click-through; the close button exits the app.
The menu uses an ImGui cursor and explicitly accepts mouse input while open.
Closing the menu releases mouse capture and resets menu input state.
The overlay uses a layered window with the transparent style while the menu
is hidden so clicks can pass through; this Windows path requires testing.
For testing, use windowed or borderless mode and close older copies first.
   Without a game window, press Insert to open the standalone preview.

CMake is also supported from an x64 Visual Studio developer terminal:

    cmake -S . -B build
    cmake --build build --config Release

Both build routes copy assets, Fonts and catalogue next to the executable.
Keep those folders with the executable when moving it.
The exact bundled ImGui 1.93.1 WIP core and matching Win32/DX11 backends are used
once, from third_party/imgui. Do not add a second ImGui copy.

## Menu size

The normal panel size is 860 x 640 pixels. It only shrinks if the host viewport
cannot fit it with a small margin. All five tabs use the new proportions. The weapon list and finish gallery have
more vertical space, and finish cards have larger image areas.

## Included UI

Aimbot, ESP, Skin Changer, Misc and Settings remain present. Apart from the live
ESP features listed below, controls are local previews.
ESP retains its navy grid, transparent character, Box Off/2D/3D and Chams
Off/Flat/Glow previews, colour pickers and in-view/behind-walls preview colours.
Skin Changer retains catalogue browsing, finish cards, wear, seed, name tag,
StatTrak and local preset save/load. Shadow Daggers remains under Knives.

Artwork and metadata resolve relative to the executable rather than the working
directory. Skin Changer preset files still use the current working directory:
catalogue-preview-default.cfg and catalogue-preview-alternate.cfg. Use a writable
working directory (Visual Studio's default project directory is suitable).
Existing host configuration files do not map to the new preview controls.

## Experimental live ESP

The live overlay supports player 2D and 3D boxes, player names, health bars, and
team filtering, snap lines, distance labels, dropped-weapon labels and the maximum distance setting,
using the corresponding controls and colours on the ESP tab. Distance is
calculated from the local player's origin, using 0.0254 metres per game unit.
When the local origin cannot be read, labels and range filtering are skipped.
The world controls discover unowned weapons and bomb, chickens and hostages
every 250 ms and refresh their positions each frame. Player weapon and defuse
kit labels use their service pointers; radar uses local view angles and player
positions. These additions depend on build-specific layouts and require live
verification. Radar is a simple local relative display, not a map overview.
The ESP toggle is the master control. Team check hides players on the same team.
The head position is estimated from the origin, so boxes can be inaccurate for
crouched players. The 3D box is an approximate standing-sized, world-aligned
volume rather than the player's actual pose or collision bounds. Skeletons,
Other entities, grenade prediction and spectator list remain preview-only. Skin Changer remains a
local catalogue/preset preview.

ESP normally reads the game using a read-only Windows process handle. The
experimental Players > Glow control is off by default and requests a separate ordinary
write-capable process handle to set player glow colour and enabled fields.
Chams > Flat additionally tries the player model render-colour field, and is
off by default. This is an experimental tint, not a verified flat material or
through-wall effect; the Wall preview control only affects the menu preview.
Glow and model tint each have their own colour and cleanup state.
It attempts to restore the original values when disabled or on normal shutdown,
provided the same player is still present and values still match. Restoration
cannot be guaranteed after crashes, disconnects, entity reuse or game changes.
Glow is not a flat material effect and does not distinguish visible and
occluded players. Its colour is set beside the Players > Glow toggle. The
game's glow renderer controls outline width; this build has no verified width control.
Glow uses a short-interval worker to reapply the enabled flag when it is reset.
The interval is subject to Windows scheduling, and it is not synchronized to
the game render loop, so it may not eliminate flicker. The reset counter now
samples more often and cannot be compared directly with the old frame-based count.
It does not inject code, change privileges or bypass anti-cheat. Glow has not
been verified in game and may not work with this build's renderer.
The current offsets are a fixed public cs2-dumper snapshot for CS2 build 14192,
generated on 23 October 2026 from https://github.com/a2x/cs2-dumper.
A different or unreadable build is rejected.
The status panel displayed while the menu is open shows connection errors and
unsupported builds. Its diagnostic line also shows controllers, resolved pawns,
valid players and players projected onto the screen after the team filter. An update requires a freshly verified matching snapshot,
including its entity-list layout, and subsequent Windows testing.

This integration has not been built or run on Windows or verified against a
running game. Access can fail due to Windows or game protections. No claim is
made that it is undetectable or that it will work after a game update.

The status panel has a 0–50 ms prediction slider (default 0/off) and shows
the last overlay frame interval and observed interval between position changes.
The latter is a single observed sample, not a definitive CS2 update rate.
Prediction uses recent measured movement, stops after 100 ms without a change,
and rejects implausible speeds. It may overshoot during reversals or jitter on
irregular updates. Reset to zero if it looks worse. Settings are not persisted.
The overlay frame interval does not measure end-to-end presentation latency.
Position and camera sampling happens after menu construction, and the DirectX
device requests a one-frame queue to reduce avoidable overlay delay. Actual
latency depends on the game, display and Windows compositor; verify in game.

## Catalogue thumbnails

All 2,168 unique image URLs referenced by the bundled weapon and finish metadata
have a verified local PNG thumbnail under assets/catalogue-cache. The thumbnails
fit within 256 x 256 pixels and preserve transparency. No first-run image download
is required when this folder is deployed with the executable.

Both build routes copy this image folder beside the executable automatically.
If you move the executable manually, copy assets, Fonts and catalogue with it.
Copying only the EXE will omit the images.

A background WinHTTP worker remains available for future uncached catalogue URLs.
Downloaded files persist in %LOCALAPPDATA%/Arctic/catalogue-cache.
The optional loader requires internet for uncached images and retries failures
after 60 seconds. The bundled catalogue works offline.
catalogue/image-audit.json records the complete current cache audit.

## Integration details

CArcticMenu.cpp adapts the existing host calls to base_ui::Render, handles the
font/style setup and exposes panel bounds for screenshot cropping.
Main.cpp initializes the WIC/DX11 loader after the backends, releases textures
before destroying the device, and reinstalls the loader after device recovery.
The downloader stops before teardown; WIC decoding and GPU uploads remain on the
render thread. Downloads use HTTPS, timeouts, bounded file sizes and temporary files.
The menu is constrained to the viewport so resizing cannot strand its header
controls outside the window. The sidebar hint now matches the host's Insert key.

Read VALIDATION.md for what was actually tested. README-Previous-Host.md preserves
the old host documentation for reference; its UI descriptions and validation
claims do not describe this revision. ARCTIC-UI-INTEGRATION.md documents the
original portable package and custom texture-loader contract.


## Folder guide

- `docs/`: integration notes, internal status, validation and previous host documentation.
- `tests/`: test sources and build scripts.
- `third_party/`, `Licenses/`: dependencies and licences.
- `assets/`, `Fonts/`, `catalogue/`: required runtime content.
- `research/`, `backups/`: retained reference material and recovery snapshots.
- `x64/Release/`: retained Windows release build with its runtime assets.

Source files and build entry points remain at the project root to preserve existing include paths and build scripts. See [cleanup record](docs/CLEANUP.json) for removed generated files. Visual Studio regenerates `.vs/`; build scripts regenerate test output folders. The smoke script uses compiled objects in `Arctic-C.AABDBA90/`, which have been retained.

## Mac UI preview

Double-click `Preview-Mac.command` to build and open the shared UI on macOS. See [Mac preview instructions](docs/MAC-PREVIEW.md).
