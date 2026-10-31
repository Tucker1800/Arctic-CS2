# Runtime offset discovery

The Windows internal DLL now discovers selected offsets from the loaded game.
It uses signature scanning plus schema metadata traversal, following the
approach described by
[RuntimeCS2OffsetDumper](https://github.com/idk-this/RuntimeCS2OffsetDumper).
Arctic has its own bounded reader/scanner rather than embedding the upstream
process attachment code. The signature definitions and schema layout are based
on that project's `config.json` and C++ implementation, inspected 2026-11-01.

## Automatic behaviour

Both Windows build routes copy `runtime-offsets.json` beside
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

`tests/runtime_offsets_test.cpp` checks signature parsing, duplicate matches,
negative RIP displacements, truncated instructions, missing fields, valid
zero-offset fields, invalid counts and cyclic schema chains with synthetic
memory. The existing ESP mock check verifies the build-pinned fallback. Shared
menu and Windows adapter syntax are checked locally; Windows adapter checks
use stubs on the Mac host. These are not a Windows DLL build or live-game
validation. Discovery success and current signatures require in-game checking.
