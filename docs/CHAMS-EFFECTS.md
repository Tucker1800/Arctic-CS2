# Expanded Chams and overlay particles

Player Chams keeps the existing Flat, Shaded and Glow IDs (1–3). New IDs 4–12
are Liquid, Metallic, Matte, Bloom, Outlines, Electric, Distortion, Hologram and
Pearl. KV3 presets come from the supplied NOSENSE material source, which credits
Spectral.win. The supplied MIT licence remains in Licenses/NOSENSE-MIT.txt.
The original validated material API and scene hooks are retained. Material
creation failure disables the effect; no new native bindings are guessed.

Visuals → Chams → **Chams effects...** provides Static, Rainbow, Breathing and
Gradient tint animation, speed and secondary tint. Gradient uses the existing
visible-glow tint as its secondary colour. Visible/hidden colours, opacity and
Glow's model/rim layering remain available. Material rendering depends on the
actual in-game shader/resources; the static 2D preview only approximates tint.
This port applies to the existing player targets, not arms, weapons or ragdolls.
Reactive combat-based animation has not been added.

As agreed, **Particle Chams (overlay)** uses ImGui geometry, not native .vpcf
particles. Particles.h/.cpp implement bounded animated particles, and
ParticleChams.h/.cpp adapt those to the existing ESP player rectangles. Four
styles are available: Orbiting sparks, Electric glow, Electric arcs and Star
glimmer, with radius, orbit speed and colour. Existing ESP master/team/range
filters apply; particles are also shown by the static character preview.
The source's game-thread particle backend, ticket queues, resources and native
frame-stage bindings are not imported or represented as active.

New options persist in configs. Older configs use static tint and particles off.
Existing Chams IDs and pass ordering remain compatible. No native Windows/game
session was available to verify the new shaders. Portable checks exercise KV3
presets/depth flags, particle geometry, config round-trips and old pass ordering.
