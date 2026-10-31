# Miscellaneous features

## Movement and Untrusted Mode

Misc > Movement now has an **Untrusted Mode** button above all nine movement
controls. It is off by default. The button turns red when enabled, and the
movement options are labelled **RED FLAGS**, with a locked/unlocked indicator.
All nine controls are disabled until this mode is enabled. Turning it off stops
runtime movement immediately while retaining the selected options for later.
The mode is saved with menu configurations; older configurations default it off.

Bunny Hop is implemented experimentally in the Windows DLL: enable Untrusted
Mode, enable Bunny Hop, close the menu and hold Space. Its CreateMove callback
requests a jump when grounded and a release in the air, once per client tick.
It requires build 14194, uniquely resolved CreateMove/network signatures and
runtime health/ground-flag/movement-type fields. The jump button address and
encoding remain pinned to that build. Missing data, death, ladders/noclip,
menu opening, focus loss, toggle disablement and stopping suppress the feature.
Cleanup releases only the last jump state still owned by Arctic.

The approach is informed by
[SpaggetiHop](https://github.com/Moms-Spaggeti02/SpaggetiHop), with an independent
adapter integrated into Arctic's existing hook and shutdown lifecycle. It does
not alter view angles or subtick timing arrays. Tick-perfect/server timing is
not verified. The other eight movement controls remain preview-only even when
Untrusted Mode unlocks them.

## Utility features

The selected offsets in `MiscOffsets.hpp` come from
[sezzyaep/CS2-OFFSETS](https://github.com/sezzyaep/CS2-OFFSETS), reporting build
14194 and generation time 2026-10-30T22:27:00.351724900+00:00. The module offsets
match Arctic's existing snapshot. These are now the build-pinned fallback.
A complete runtime-discovered Misc offset group takes priority; see
[runtime offset discovery](RUNTIME-OFFSETS.md). Fallback requires build 14194.

Hit Sound now plays the asynchronous Windows system sound when the local
player's `CCSPlayer_BulletServices::m_totalHitsOnServer` counter increases.
Log Events > Hits displays the increase for four seconds. Several hits between
frames produce one sound and a combined count. This counts server-reported hits,
not attributed victims, kills or damage amounts; availability/timing depends on
the game exposing the counter. System sound settings can mute the sound.

Log Events > Damage displays local health lost, including fall/world damage and
death. It does not identify an attacker. Both logs keep at most six messages.
Samples reset on loss of focus, opening the menu, pawn changes, failed reads or
disabling all Misc features; hit sampling also resets on respawn or service
changes. Existing counts are baselined without sound on first observation.

Prevent AFK Kick is implemented experimentally in the Windows internal DLL.
It uses the existing build-14194 engine build-number, local-pawn and health
offsets, or their runtime-discovered equivalents, to require a supported build
and a living local player. It operates
independently of ESP. Enable it under Misc > Features.

After 30 seconds without system input it sends one small horizontal mouse
movement, alternating direction each time. It pauses while the menu is open,
the game lacks foreground focus, the player is dead or unavailable, or shutdown
is requested. Returning to an eligible state starts a new 30-second interval.
The pulse can move the player's aim slightly. No buttons are held and no game
memory is written. Actual prevention of server kicks has not been verified.
It is unavailable in the Mac preview and the old external host.

The remaining menu options are preview-only, with explanatory hover text:

- Air Strafe, Jump Bug, Standalone Quick Stop, Strafe Assist,
  Edge Jump, Slow Walk and Fast Ladder need movement/input data and command
  integration. The linked repository includes button addresses, flags and
  velocity fields, but those alone do not specify command layout, button-state
  transitions or timing. These features have not been implemented.
- No Fall Damage cannot be implemented reliably by changing local state;
  damage is determined by the server.
- Quick Switch, Super Toss and Automatic Grenade Release need weapon action
  state and command integration.
- Unlock Loadout and Auto-Accept Matchmaking need game interfaces that are
  not exposed by the current runtime.
- Misses, Purchases and Round Events need an event source. Health changes
  on other players cannot reliably identify who hit them.
- Automatic Purchase needs round/team/economy state and a purchase policy.

Verification includes focused tick-state and mocked hook/memory checks for
Bunny Hop, and the existing menu smoke check covering mode gating, config
migration, runtime gating and all five tabs at four sizes. The Windows DLL was
not compiled or exercised in-game on this Mac host.
