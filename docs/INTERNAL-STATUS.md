# Arctic Internal — integration status, 29 October 2026

Active project: `C:\Users\Owner\Documents\Cheating\Arctic-Internal`.
Release DLL: `x64/Release/ArcticCS2Internal.dll`.

## Integrated

- Preserved this project's ESP drawing, prediction, world labels and weapon icons.
- Added the material chams renderer: Off, Flat, Shaded and Glow, with visible and
  behind-wall colours. Chams follows ESP enable and team check, independently of the ESP distance slider.
- Removed the old player-outline glow switch, colour setting, memory writes,
  reset diagnostics and console-width helper. Glow remains a chams material style.
- Added stop/unload handling: End or menu Exit disables hooks, restores the window
  handler, releases UI resources and checks outstanding callbacks before releasing
  the DLL's loader reference. If cleanup cannot establish that unloading is safe,
  the DLL stays stopped and records a reason in `%LOCALAPPDATA%/ArcticCS2/internal-stop.txt`.
- Retained the existing SDL mouse-release/restore integration.

## Validation

Release build: zero errors, 16 existing conversion/deprecation warnings.
The destination DLL passed the isolated DX11 host test: 40 menu frames, resize,
shader/output restoration, DLL removal and 30 further host frames.
Updated mock ESP tests passed, including distance-filtered chams targets, team
filtering, build mismatch and legacy tint restoration. SDL input and guarded
memory tests passed. Chams primitive-buffer tests passed.
The ESP drawing section was compared against the backup and is unchanged.

Actual material appearance in CS2 has not yet been verified. The renderer requires
build 14193 and matching scene/material module versions. Fully culled player models
may not generate primitives for chams. The destination ESP retains its existing
process-memory reads; the chams renderer uses guarded in-process access.

## Use and limits

Fonts, artwork and catalogue are now embedded in the DLL; see [offline assets](OFFLINE-ASSETS.md). Select a chams style and enable
Visible and/or Behind walls with ESP enabled. The Internal status panel reports
material/hook readiness and primitive counts.

Restart CS2 once if an older DLL is still resident, then load this release normally.
Manual mapping is unsupported. Extra loader references, chained window handlers
or unresolved callbacks can prevent unloading. Chams uses the existing DX11 host;
Vulkan is unsupported. No injector or anti-cheat bypass is included.

Pre-merge files and the previous DLL are saved under `backups/before-chams-merge-20261029-165500`.
The supplied Games8Th reference license is shipped beside the DLL.

## Chams distance / wall follow-up

Removed the ESP distance cutoff from chams targets. Added the supplied reference
base's translucent/blend settings to Flat/Shaded hidden materials and versioned
material names to avoid reusing earlier cached definitions. Glow already had these
settings. Added visible/hidden primitive totals and empty hidden-call counters.
Build and mock range/team tests passed. These counters measure generated primitives,
not pixels visible through walls. Full behind-wall rendering, especially Glow and
engine-culled models, remains unverified and may need additional scene-pass work.

## Chams pass ordering follow-up

User reported hidden/visible primitive counters increasing with zero empty hidden
calls, but incorrect visible colours and missing Shaded through walls. Added an
exact-build guarded hook after the scene primitive sort (RVA 0xed4c0; inspected
locally, evidence in research/chams-sort-abi.txt). Within each list, world entries
stay first, hidden custom materials follow, then visible custom materials or the
original foreground model for hidden-only mode. Relative order and primitive
fields are preserved. Shutdown disables both scene hooks before stack draining.

Shaded now uses csgo_complex.vfx with model tint, white texture and neutral normal
instead of using generic.vfx for an unsupported hidden variant. Material names
were advanced to r3 to avoid reusing the older cache definitions. Diagnostics
include reordered lists and sort failures on separate lines.

Ordering unit tests cover all material styles, hidden-only foreground, stable
ordering, unrelated geometry and field preservation. Release builds successfully.
This does not force generation of engine-culled models or move geometry across
separate render lists. In-game visible/hidden colours still need verification;
passing isolated tests does not demonstrate final game shading.
