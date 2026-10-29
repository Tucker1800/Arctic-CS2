# Arctic CS2 internal DLL — 29 October 2026

This separate project builds an actual DirectX 11 internal renderer as
`x64/Release/ArcticCS2Internal.dll`. The original external project is untouched.
Arctic's menu, fonts, colours and controls are retained, with an INTERNAL badge.
`main.cpp` and `Renderer.cpp` remain as external-host references, excluded from
both DLL build definitions.

## Implemented

- Present/ResizeBuffers hooks using upstream MinHook v1.3.4. Frames draw into
  the host swapchain without a separate DirectComposition overlay window.
- Guarded in-process reads/writes replace process handles and remote memory
  APIs. Updated global offsets require engine build 14193; the build gate remains.
- Existing player ESP, prediction diagnostics, world labels, radar, glow and
  experimental tint retain their earlier functionality and limitations.
- Insert toggles the menu. F9 requests a screenshot next to the DLL. End, the
  menu Exit action, or exported ArcticRequestStop requests stop.
- Host output/depth/shader state restoration and release of our render target
  before resize. Device removal/reset releases resources for reinitialization.
- Fixed the DllMain stack overflow: a 64 KB automatic path buffer was reserved
  even for notifications on small-stack OS threads. It now uses the process
  heap during process attach only.

## Lifecycle and limits

Ordinary Windows loader initialization is required in a process named cs2.exe.
The renderer selects a visible SDL_app game window in the same process. Keep
Fonts, assets and catalogue beside the DLL. No injector, anti-cheat bypass or
manual-mapping support is included.

After hooks are installed, stop disables hooks and releases UI/graphics state
but **keeps the DLL and trampoline storage resident until process exit**. Do not
call FreeLibrary or unmap it. In-flight callbacks and other overlays' window
handler chains can still reference the code. Cleanup waits for a render frame
if presentation has paused. Restarting after stop requires a host restart.

Vulkan, Present1-only hosts, explicit ResizeBuffers1 interception and hot unload
are not supported. Device-loss recovery is implemented but not fault-injected.
Fullscreen/alt-tab, map changes and other-overlay coexistence remain unverified.
The SDL3 menu adapter now changes relative mouse mode on the window thread,
suppresses re-enabling it while the menu is open, and restores the game's latest
requested mode on close/stop. Live menu interaction awaits user retest.

Material chams are **not implemented**. Experimental tint is not working chams.
Previously preview-only menu controls remain preview-only. F9 is ported for
ordinary RGBA/BGRA buffers, not HDR, and awaits an in-game visual check.

## Verification

- MSVC Release x64 build succeeded with 17 existing warnings and no errors.
- Isolated DX11 test rendered 40 frames of Arctic's actual menu, resized,
  verified output attachment and compute-shader preservation, stopped, and
  verified restoration of the original window handler.
- Local-memory tests passed valid/read-only/inaccessible/freed/null cases.
- Adapted mock ESP tests passed player rendering, prediction, 3D boxes, distance
  filtering, dropped weapons, glow reset/reapplication/restoration, tint
  restoration, team filtering and build mismatch.
- The read-only 14193 check verified newly signature-located globals against the
  running practice map: local health/team, player entries, scene origins,
  dormancy and view matrix. Evidence: research/current-offset-verification.json.
- SDL3 fixture tests passed release, suppression and restoration, including
  restoration of a changed game request, all on the window thread.
- Tests did not inject into or modify a CS2 process.

Build with Build-x64.cmd, then tests/build-smoke.cmd for test tools. Run
tests/bin/local_memory_test.exe and tests/bin/esp_mock_test.exe. Run
tests/bin/cs2.exe with the absolute DLL path to open the temporary isolated
graphics-test window. The old dll_lifecycle_smoke.cpp targets the superseded
self-unloading prototype and is not the current integration test.

Diagnostic exports: ArcticRuntimeState (0 starting, 1 waiting, 2 rendering,
3 stopped, 4 failed), ArcticRenderedFrames, ArcticDrawVertices, and
ArcticSetMenuVisible(BOOL), which queues a request to the render thread.

## Supplied bases

See research/REFERENCE-BASES.md and research/reference-pattern-results.json.
Archives were inspected as source, not executed. Their menus and gameplay
systems were not imported. Games8Th provides matching material candidates;
their ABI, data layouts and lifetimes still need validation before use.
