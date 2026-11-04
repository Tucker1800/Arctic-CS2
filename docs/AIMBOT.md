# Basic Aimbot

Enable **Enable Aimbot** and **Target Players**, choose an aim key and hold/toggle
mode, then close the menu. Default activation is right mouse held. Targets are
selected by the smallest angular distance from the view direction. FOV is the
full cone angle in degrees (a value of 20 allows 10 degrees on either side).
Smoothness 1 snaps; larger values ease toward the target with frame-rate
independent smoothing. Reaction Delay restarts when the selected player changes.

**Target Lock** retains the selected player while activation remains on and that
player still passes every enabled filter and stays in FOV. If the player dies,
becomes immune, changes identity/team, disappears or leaves FOV, the runtime
selects another eligible target and restarts Reaction Delay. Releasing hold,
turning toggle mode off, opening the menu or losing focus clears the lock.
The option is saved in configs; older configs default it off.

Target Players selects enemies by default. Target Team also permits teammates;
Target Enemies Only overrides that permission. Dead, dormant and spawn-immune
players are excluded. Named bones cover Head, Neck, Chest, Stomach and Pelvis.

The runtime reuses the ESP attachment, controller/handle validation and player
sampling, but does not require ESP drawing to be enabled. Camera position comes
from the existing validated first-person view-matrix calculation. Opening the
menu, losing focus, dying or unloading clears activation and prevents writes.
Toggle mode requires another key press after a pause.

Only runtime-resolved offsets for build **14194** are accepted. The view-angle
binding must also match that build's existing verified address. The bone lookup
uses the same signature-checked native function and 32-byte transforms as the
existing skeleton renderer. Missing schemas, invalid data or mismatched builds
leave aiming inactive; the in-game diagnostics explain the reason. Life-state
and immunity schema names were checked against the project's existing
[14194 offset source](https://github.com/sezzyaep/CS2-OFFSETS/blob/main/client_dll.hpp).
No replacement hard-coded schema offsets were added.

Visibility/raycast, smoke, flash, recoil control, silent aim and auto-stop are
not implemented in this basic pass. Their controls are unavailable, except that
old profiles can clear previously enabled values. Any such value left enabled
blocks the basic runtime rather than silently skipping a requested check.
Aiming does not fire the weapon.

Validation includes portable angle/filter/activation tests, a mocked process
adapter exercising the guarded view-angle write, and a Mac UI build. A real
Windows/game session is still required to verify native bone lookup, view-angle
writes and the supported build. The standalone Mac preview only renders the UI.
