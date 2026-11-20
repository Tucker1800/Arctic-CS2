## Latest published CS2 build — 19 November 2026 (14199)

The current public CS2 patch is Steam build 26772654, released 19 November 2026. The newest independently accessible build-numbered offset snapshot was generated 2026-11-19 04:38 UTC for CS2 build 14199, and is recorded in [CS2-OFFSETS-14199.json](CS2-OFFSETS-14199.json). The [cs2-sdk.com](https://cs2-sdk.com/) website still serves a **build 14184** dump from 25 September 2026, so do not copy those globals into build 14199.

**Runtime note:** The JSON snapshot is reference data only; Arctic's embedded `Runtime-Offsets.json` contains signatures that resolve globals and fields against the game's loaded binaries. The build 14198 native function RVAs and module verification in this document are not proven compatible with build 14199. Do not promote native hooks, chams or skin refresh to build 14199 without verifying their entry bytes/ABI against updated game modules. No build 14199 gameplay or DLL build verification was performed for this metadata update.

---

# Installed build audit â€” 19 November 2026

Installed `steam.inf`: patch `1.41.9.8`, source revision `11251667`, version date 17 November 2026. Added build 14198 alongside the existing build profiles.

`client.dll`: PE timestamp `0x6AFD14C1`, image size `0x0298D000`, SHA-256 `39de4a6d1881ebf9726a43ffcb1e05ce12d007750053afc52eed5a97b7d21c7d`.

Verified against the installed module files:

| Binding | RVA |
|---|---|
| FrameStageNotify (unique existing signature) | `0xB63350` |
| Current input callback | `0xB5BA30` |
| GatherMovement | `0xB56340` |
| Gather call return address | `0xB5BD1C` |
| OverrideView (unique existing signature) | `0xB929B0` |
| Enter third person | `0xB59DE0` |
| Enter first person | `0xB59D00` |
| Camera input pointer | `0x2230210` |
| Camera command interface pointer | `0x2552B50` |

Disassembly confirms the input callback calls GatherMovement at `0xB5BD17`, its input block remains at `0x228`, button words at block+`0x30/0x38/0x40`, and movement axes at block+`0x48/0x4C`. OverrideView still references FOV at `0x498`; the camera commands reference the pointers above and third-person flag `0x229`. Runtime entry-byte checks remain enabled.

The existing core global signatures still resolve uniquely in the installed client, engine and schema modules. Their current RVAs are discovered at runtime rather than copied into older fixed-build fallbacks. The legacy `dwCreateMove` signature does not match this build; build 14198 uses the separately verified gathered-input callback and does not enable that legacy path.

Chams accepts the matching scene/material module pair: scenesystem timestamp `0x6AFCFDFC`, size `0x978000`; materialsystem2 timestamp `0x6AFCFDD8`, size `0x186000`. The scene vtable entry, draw-sort prefix and material function remain at the existing RVAs. Tier0 is unchanged at timestamp `0x6AF4A3E4`, size `0x401000`. Existing runtime validation remains enabled.

Existing skin-operation signatures resolve uniquely. Legacy build-14194 skin refresh bindings remain build/file restricted; they were not relabelled as compatible. Schema fields and skin-layout compatibility still require runtime discovery. No live game was running during this audit, so gameplay behavior and runtime schema compatibility are unverified.

Release x64 build and runtime-offset regression checks passed. Compiler warnings remain in unrelated existing code. Unrelated existing edits in `DllMain.cpp` and `InternalRuntime.cpp` were retained and are included in the build.

## Earlier runtime implementation notes

# Runtime offset discovery

The Windows internal DLL now discovers selected offsets from the loaded game.
It uses signature scanning plus schema metadata traversal, following the
approach described by
[RuntimeCS2OffsetDumper](https://github.com/idk-this/RuntimeCS2OffsetDumper).
Arctic has its own bounded reader/scanner rather than embedding the upstream
process attachment code. The signature definitions and schema layout are based
on that project's `config.json` and C++ implementation, inspected 2026-11-01.

## Automatic behaviour

Both Windows build routes copy `Runtime-Offsets.json` beside
`ArcticCS2Internal.dll`. Leave it there. The existing DLL worker scans on startup,
then checks every 30 seconds for changed module identities or a changed config.
A complete unchanged result is cached for the current process. Incomplete
results retry, which allows for game schemas becoming available after startup.
The render thread reads immutable snapshots without performing scans.

The Internal status window displays the discovered build, global/field counts,
and Misc/ESP readiness. Missing configs, unavailable modules, bad signatures,
ambiguous matches and missing required schema fields produce a diagnostic and
disable that runtime snapshot. An incomplete group never mixes discovered
values with old constants. Config errors also invalidate the previous snapshot.
Only the existing build-14194 fallback is permitted when discovery fails.

This is local runtime discovery. It does not download offsets or executable
code from GitHub. If signatures change, replace the relevant signature entries
in the sidecar config; recompilation is not needed for signature changes.
Changes to schema-system internals can still require a code update.

## Features using discovery

- Misc: local-pawn address, health field, bullet-services pointer and hit
  counter. A complete discovered group can operate on another build, provided
  the signatures, schema layout and expected field meanings still match.
- Bunny Hop: CreateMove function address, network-game-client pointer, client
  tick field, health, ground flags and movement type. Hook ABI, tick-field
  expectation, jump button address and encoding still require build 14194.
  The config's `address: true` entries resolve the unique instruction location
  itself rather than reading an immediate or RIP-relative target. The
  CreateMove signature comes from SpaggetiHop's implementation. Runtime status
  reports the group's readiness separately from Misc/ESP.
- ESP: entity list, local pawn, matrix, view angles, highest entity index,
  player health/team/name/handle, scene-node data, ownership/name lookup,
  collision bounds, render colour, weapon services and defuse-kit fields.
  This path still requires build 14194 because entity paging, skeleton data
  layout and native bone lookup are not resolved by this scanner. Resolved
  offsets refresh on attachment or when the published snapshot changes.

Chams and inventory/skin native functions retain their existing build/module
checks and signatures. Runtime schema discovery does not validate their
function calling conventions or material/inventory layouts. This integration
therefore does not promise that every feature survives game updates.

The scanner uses read-only access to the current process. It requires a unique
match, handles signed RIP displacements, bounds instruction reads and module
targets, reads only accessible executable regions, and caps schema scopes,
hash nodes and field traversal. It invokes no game schema functions. The
underlying schema-system container offsets are still assumptions inherited from
the referenced dumper; failed or incomplete discovery is expected after some
updates.

## Limited verification

`tests/Runtime_Offsets_Test.cpp` checks signature parsing, duplicate matches,
negative RIP displacements, truncated instructions, missing fields, valid
zero-offset fields, invalid counts and cyclic schema chains with synthetic
memory. The existing ESP mock check verifies the build-pinned fallback. Shared
menu and Windows adapter syntax are checked locally; Windows adapter checks
use stubs on the Mac host. These are not a Windows DLL build or live-game
validation. Discovery success and current signatures require in-game checking.
