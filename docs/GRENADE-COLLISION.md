# Grenade prediction: smooth rendering and official map coverage

The ESP → Grenade prediction toggle is unchanged. Workshop maps are excluded.
All 24 currently installed playable official packages have OBJ collision assets
and validated BVH caches in `x64/Release/collision`.

## Rendering changes

- Simulate filtered inputs every render frame instead of reusing a 35 ms snapshot.
- Draw every adjacent trajectory segment; the previous every-other-segment skip
  made the arc visibly disconnected.
- Store a point for every simulation tick, including explicit bounce contacts.
- Recover first-person eye position and aim from the same current view/projection
  matrix used for drawing. This handles crouched eye height and avoids mixing a
  current camera with a separate command-angle sample. Invalid or third-person
  camera poses use the estimated player-eye fallback.
- Keep wrap-aware input smoothing, with shorter origin/angle time constants
  (8/12 ms). Inherited velocity remains filtered separately.
- Remove the wall-clock simulation cutoff that could return different partial
  paths for identical inputs under changing CPU load. Geometry traversal, tick
  counts, contact counts and bounce counts remain bounded.
- While verified map data is missing, stale or loading, withhold the trajectory
  and show a waiting message. The renderer no longer swaps a floor-only estimate
  for a different real-map path when loading completes.

## Geometry and caches

Physics comes from each installed package's `maps/<map>/world_physics.vmdl_c`,
exported using Source 2 Viewer 20.1.7467. The converter checks the expected
standalone-physics export matrix and keeps the original Source-coordinate
position buffers. It does not use decorative render meshes.

Triangle faces, edges and vertices are queried continuously with a radius-2
sphere against a BVH. Multiple contacts within one tick are resolved. Release
positions are swept from the eye to avoid crossing nearby walls.

Duplicate vertex coordinates are shared without changing triangle geometry.
Runtime triangles reference those shared vertices instead of storing three
coordinates and repeated bounding/centroid data in every triangle. This permits
large official maps such as Boulder without the old 3M-vertex/256 MiB rejection.
Limits are now 512 MiB OBJ, 6M unique vertices, 12M triangles, 24M lines, 4096 bytes
per line and finite aligned coordinates within ±200,000 units. Allocation hints
from the manifest are validated before reserving memory.

Each OBJ manifest binds map identity, resource, alignment, exporter and SHA-256
of both the OBJ and installed VPK. `solid` groups are retained even when combined
with light/sound-blocking tags; grenade-clip and appropriate pass-bullet surfaces
are retained. Player/NPC-only clip, sky, water, window-only and unknown/non-solid
volumes are excluded. Read each manifest's `skipped` list for exact exclusions.

Prebuilt `.obj.bvh` caches avoid reparsing the large OBJ and rebuilding its tree
on every map switch. Cache SHA-256 is declared in the manifest. The binary header
also binds the OBJ digest and alignment. Loading validates bounded counts,
file size, vertices, triangle indices/normals, ordering, node bounds and an
acyclic connected tree. Missing, damaged or stale caches rebuild from a verified
OBJ off-thread; they never bypass the OBJ/VPK checks. Cache files are bounded to
768 MiB. Geometry workers run below normal priority.

Map identity still requires the existing authenticated loopback GSI feed within
three seconds. File fingerprints are checked once per second, now including the
cache. Map/session generations reject completed jobs from a previous map. Failed
identical files are not rehashed every frame. Pending loads drain before unload.

## Installed map coverage

Arms Race: Baggage, Pool Day, Shoots, Shoots Night.
Hostage: Italy, Office, Shelter.
Defuse: Ancient, Ancient Night, Anubis, Boulder, Cache, Debris, Dust II, Eldorado,
Fachwerk, Inferno, Mirage, Nuke, Overpass, Poseidon, Train, Vertigo.
Also includes `rush_001`.

For a future map package/update, run:

```powershell
.\tools\Export-InstalledMapCollisions.ps1 `
  -Cli 'C:\tools\Source2Viewer-CLI.exe' `
  -MapsDirectory '<CS2 game>\csgo\maps' `
  -ScratchDirectory 'C:\scratch\arctic-map-exports' `
  -OutputDirectory '<Arctic DLL directory>\collision'
```

This enumerates the installed playable stock packages and excludes vanity/menu
packages and Workshop content. It records per-map results in
`map-export-results.json`. With the included `installed_map_test.exe` built, it
also prepares/validates the BVH caches. Otherwise OBJ support works, with a slower
initial parse. Build that helper with `tests/build-grenade-collision.cmd`.
The exporter requires Node.js and the validated Source 2 Viewer 20.1 CLI; an
unrecognized exporter/placement fails rather than guessing alignment.

## Approximation limits

The input filters remain, and the simulation is still an estimate of a
full-strength throw. The release offset, throw/fuse constants, spherical hull,
64 Hz integration and uniform restitution are approximate. Static geometry does
not update moving doors/props, player bodies or destroyed breakables. Sky/water
interaction and window break-through behavior are not simulated. Source package
hashes verify installed files, not a modified remote server or an older map
already loaded in a running game.

HE 350u, smoke 144u, molotov 180u and incendiary 150u circles remain explicitly
approximate reference radii, not verified current convars or guaranteed effect
boundaries. They are horizontal projected rings at detonation height, not
terrain-draped contours. Damage occlusion, smoke volume and individual flame
patches are not simulated. Airborne fire timeouts have no fire footprint; flash
and decoy have endpoint markers without a fixed effect circle.

## Verification commands

```powershell
.\tests\build-grenade-collision.cmd
node tests\physics-converter-test.cjs
.\tests\grenade-bin\installed_map_test.exe x64\Release\collision '<CS2 game>\csgo\maps'
.\tests\grenade-bin\installed_map_test.exe x64\Release\collision '<CS2 game>\csgo\maps' --warm
.\Build-X64.cmd
```

The first map pass prepares missing caches. The warm pass tests additional
positions spread across map bounds. Both verify source hashes, sphere contacts,
repeated-input determinism and continuous trajectory sampling. See the latest
handoff report for counts/timings. These are offline tests; the revised renderer
has not been visually verified inside a match. No injection/evasion mechanism
was added or changed.

Sources: [Source 2 Viewer physics export fidelity](https://s2v.app/ValveResourceFormat/guides/format-support),
[physics exporter](https://github.com/ValveResourceFormat/ValveResourceFormat/blob/master/ValveResourceFormat/IO/Gltf/GltfModelExporter.Physics.cs),
[coordinate conversion](https://github.com/ValveResourceFormat/ValveResourceFormat/blob/master/ValveResourceFormat/IO/Gltf/GltfModelExporter.Conversion.cs).
