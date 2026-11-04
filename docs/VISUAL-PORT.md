# Additional ESP styles

Adapted from the supplied `cs2-internal-main` source, specifically
`src/features/visuals/player_esp.cpp` and `settings.hpp` (NOSENSE contributors,
MIT). The full licence is retained in `Licenses/NOSENSE-MIT.txt` and included in
Windows/CMake asset copies.

New Visuals controls:
- **Box style**: Full, Corners or Rounded, applied to 2D player boxes. Rounded
  boxes also round the existing fill. 3D boxes keep their current rendering.
- **Bar style**: Solid, Gradient or Segmented for health and armour bars.
- **Bar values**: numeric health/armour values next to enabled bars.
- **Snap line style**: Solid or Dashed.

`src/menu/VisualEnhancements.hpp` is shared by the live ESP and static character
preview. Existing colour/opacity controls apply to the new styles. Armour still
uses actual armour in game and a 75-point sample in the preview. No new offsets,
patches, native game hooks or rendering dependencies are required.

Settings persist in existing configs. Older configs default to Full/Solid,
solid snap lines and no numeric values. Style values are validated before a
profile is applied. Existing features and the no-head-circle skeleton remain.

Portable drawing tests cover each style and invalid geometry; config tests
cover persistence and legacy defaults. Real Windows rendering/game integration
still needs an in-game check.
