# Movement rework

Replaces the render-thread jump publisher and the double-invoked strafe
planner. Both features now run from the gathered-input hook in one pass.

## What was broken

- `ApplyAirStrafe` ran twice per tick: once before `originalCurrentMove`, once
  inside the gather hook. The second call advanced `commandCounter`, so
  `strafe::Controller` saw a new command and re-seeded from a state the planner
  had already simulated.
- `if (maxSpeed > 1.f && speed > maxSpeed) return;` disabled the strafe exactly
  when bhop made the player faster than weapon speed.
- The impulse budget was derived from a hardcoded `air_accelerate`, `air_cap`
  and `friction`, with `speed_bound` fed the weapon max speed. That always
  selected `cap * 0.5` as the projection, giving roughly a third of the
  available impulse.
- The jump machine pressed on every grounded tick and gated release on the
  physical key, so the release that makes the next hop possible was skipped.
- `keys == 0` was substituted with `{1,0}`, injecting forward movement with no
  keys held.

## What replaced it

- `StrafeSolver.hpp` derives the wish direction whose velocity projection is
  `air_cap - budget`, which is where the full impulse lands, and projects it
  onto the command axes. Held keys choose the side; with no key the turn steers
  toward the view with a dead band.
- `JumpMachine` owns the jump bit: press on the ground, one airborne grace tick
  through the takeoff command, release in the air, press again on landing.
- `BunnyHop.cpp` writes the jump triple and the axes once per command, and
  gates strafe on airborne, walk move type, water depth, and a plausibility
  bound of `2.5 * max speed` rather than the old `max speed` ceiling.

## Offsets

The command offsets are calibrated at runtime instead of trusted: the adapter
scans `CUserCmd` for a button word whose jump bit matches the physical key,
with a matching axes pair 0x18 later, and locks after two agreeing samples. A
locked layout that stops matching eight times in a row re-scans. `0x228` is the
fallback only.

## Hook

Only the gather entry point is hooked. A silent hook for more than four
seconds is treated as a wrong entry point, rejected, and re-found by signature
scan.

## Verification

`%TEMP%\bhop_status.log` records install results, layout locks, and rescan
events. The status line reports `base` (`-` until locked), `side`, `speed`,
`yaw`, and counters for `bad-layout`, `bad-state`, `read-fail` and `bad-ret`.

Expected in game: `layout locked base=0x228`, `calls` climbing every tick,
`jump` climbing while Space is held, and `axes` climbing while airborne.
If `bad-layout` climbs instead, the axes constant needs adjusting; if `calls`
stays at zero, the hook found the wrong function and the rebind loop will keep
retrying.