# Validation of this integration

Environment: Linux, not Windows.

Passed:
- Existing game-state decoder: 12 checks (retained source only; service disabled).
- Portable texture bridge: caching, asset roots, dimensions, mask/trim flags.
- All 20 colour interactions and actual preview draw colours.
- Live ESP settings snapshot tracks enable, 2D box, name, health and team filter.
- Five tabs rendered at 1920x1080, 1280x720, 800x600 and 480x320 (120 frames).
- Exact 1100 x 720 dimensions asserted at supported viewport sizes.
- Adapter minimize, close, and all five tab actions driven by ImGui mouse events.
- Build-file source references and asset presence checked locally.
- ESP compiled with simulated Win32 declarations and passed a mock-memory test
  covering attachment, projection/drawing, diagnostic counts, team filtering and build rejection.

Run the portable checks with: sh tests/run-portable.sh

Not verified here:
- MSVC compilation, Windows launch, WIC decoding and DirectComposition output.
- Insert/F9 global hotkeys, capture release on close, layered DirectComposition click-through,
  Windows focus/hit testing and real mouse input,
  screenshot PNG output and real device-loss recovery.
- Windows background downloader and persistent cache runtime behaviour.
- Live ESP compilation, process access, game build matching, entity reads,
  projection accuracy and rendering with a real CS2 client.

All 2,168 unique catalogue image URLs are matched to local cache filenames.
Every bundled PNG passed decoding and the 256-pixel maximum dimension check.
There are no missing entries in catalogue/image-audit.json.

The source ZIP excludes old executables, object files and Visual Studio caches.
It contains no newly built Windows executable. Build and check it on Windows.

Live ESP uses cs2-dumper build 14192 offsets generated 2026-10-23.
