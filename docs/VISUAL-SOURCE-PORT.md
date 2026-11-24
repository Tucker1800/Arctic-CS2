# Visual source integration — 24 November 2026

The compatible additions are adapted from the local Vesta source, with the Apache
2.0 license and NOTICE retained under `Licenses/`. HVHGOD's `decompiled` tree is
reference material, not compilable C++: no payload DLL or anonymous decompiled
function was installed or executed.

## Players

- Chams has its own card under Players, alongside the Player details card.
- View-direction lines use schema-resolved eye angles and the validated head bone.
- Ammo count reads the held weapon's current clip; unavailable/invalid clips are
  omitted instead of displaying a fabricated count.
- Scoped, defusing, reloading and flashed flags can be selected independently and
  displayed together.
- Skeleton thickness also affects the character preview. Bone joints come from
  one bounded transfer of the 32-byte transforms, using Vesta's standard joint
  indices. Invalid, collapsed and implausibly distant poses are rejected.
- The old build-14196-only skeleton restriction is removed for schema-backed
  bone reads. Legacy native bone-name calls remain limited to the internal host.

Player indicators remain accessible through the Player indicators dropdown.
Effects contains model tint, box glow/colour options, skeleton joint dots and
local lighting. View retains camera/crosshair and radar; World retains entities,
dropped items, grenade controls and environment.

## Grenade trajectory

- Reads live throw strength while the pin is held, including lob/underhand throws.
- Uses a strength-dependent eye height and a 22-unit clearance sweep followed by
  the six-unit release pullback. Velocity uses the same pitch correction.
- Reads weapon throw velocity through schema-backed weapon data when the data's
  name matches the held grenade; otherwise uses the existing estimated default.
- Uses crouched eye height when the render camera cannot supply a valid origin.
- Uses the source's two-second airborne Molotov/incendiary fuse. Standable impacts
  detonate fire grenades; walls continue to bounce.
- Adds configurable path thickness/glow, bounce markers, endpoint marker and
  estimated flight-time display.
- The existing animated smoke/fire coverage renderer is unchanged.

Physics remains estimated. Hash-matched collision meshes cover static geometry;
without one, the existing local-floor-only fallback has no walls or obstacles.
Server-custom gravity/fuses and dynamic entities are not simulated by this port.

New settings are searchable, persist in configs, and receive defaults when old
configs are imported. No new native hook compatibility was enabled.

## Verification

`VisualPoseTests.cpp` covers one-transfer pose reads, bad coordinates, collapsed
caches, missing reads, joint links and view-direction math.
`VisualConfigTests.cpp` checks saving/loading the new options and importing older configs.
`GrenadeLaunchTests.cpp` covers throw strengths, inherited velocity, angle wrapping,
obstructions, missing traces, fuse timing and impact detonation. Both run with
AddressSanitizer/UndefinedBehaviorSanitizer on macOS. The Mac menu preview also
builds and is checked separately. These checks do not replace a Windows build or
an in-game check of the resolved fields.

The supplied SDK site's public `/api/downloads` endpoint advertised build 14184
at inspection, with headers/JSON exports and no client.dll/engine2.dll downloads.
It was not used to replace build 14201 offsets or enable unverified input hooks.

## Menu cleanup

The three projects now share a C++ formatting convention for menu and shared UI
files. Compressed statements were expanded and redundant design commentary removed.
Search matching and backend behavior are unchanged by that cleanup.

CS2 uses one section-tab renderer for Visuals and Settings. The Preview button
centres its icon and label as a group. Chams has an independent card under Players;
box outline width is no longer a menu/search control. Previously saved width
values remain readable in configs.
