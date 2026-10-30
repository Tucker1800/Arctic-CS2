# Local inventory and live finishes — 31 October 2026

Active project: C:/Users/Owner/Documents/Cheating/Arctic-CS2.

Select a catalogue finish, set wear/seed/StatTrak/name and open Inventory....
Choose T or CT, then Add to local inventory or Add and equip. Status appears
inside this popup. The supplied Lootline inventory cache implementation is adapted
under third_party/lootline; its menu and injector are not used.

The native cache receives a client-side econ item. A successful native equip is
recorded for the selected side. Matching weapon definitions already owned by the
local pawn receive the local item ID, account fields and native material rebuild.
Other players' weapons are not selected. Native equip events also update the local
selection. This does not grant server-owned inventory items.

Items save under Arctic's existing configuration directory in local-inventory.txt
and are recreated on the next DLL session. On stop the game-thread callback
restores item IDs changed by this adapter and removes its cached items. If the
game thread cannot complete cleanup, unload retains the DLL conservatively.

Compatibility: read-only checks against running build 14194 confirmed unchanged
item/item-view/attribute-container/weapon-service schema offsets. The entity-list
address moved to 41020200; ESP's exact build gate and address were updated as well.
Scene/material module identities and the named-bone lookup signature are unchanged.
Evidence: research/lootline-compatibility.json, lootline-live-offsets.json and
lootline-schema-14194.json. Signature matches validate locations, not native API
semantics. No game-thread API was executed by these read-only checks.

Limits: only catalogue identifiers with an explicit definition mapping can be
created. Finishes apply live to an already matching weapon definition; converting
a stock knife to another model, forcing glove/agent models, legacy paint mesh
selection, charms and stickers are not integrated into this adapter. Native CS2
can reject an equip, especially while a loadout is locked; the popup reports this.

Automated checks cover the item-definition mapping, invalid request rejection,
queue limits, fail-closed behavior outside a supported game, existing ESP/chams,
embedded icons, mouse input, and isolated DX11 rendering/resize/unload. Actual
inventory display, equip and material appearance require in-game verification.

## Live selection changes

Finish clicks and wear/seed/name edits now publish a coalesced live selection,
independent of local inventory creation. Inventory... contains Add to inventory
and Remove from inventory; removal only visits items created by this adapter.
Vanilla uses paint kit 0. Knife selections share a live-finish slot but retain the
actual owned knife definition; no knife model is assigned by this path.

The earlier item-ID-only path was insufficient. The replacement supplies fallback
paint/seed/wear/StatTrak fields plus a fixed-capacity CEconItemAttribute list using
the engine allocator, updates the native flags, and rebuilds the world and HUD
weapon materials. The HUD weapon is located under the pawn's arms node by owner
handle, following the supplied source, rather than by the weapon attachment field.
Original attribute lists, item IDs, name, quality/flags and fallback fields are
restored when an override ends. Temporary attribute buffers are engine allocations
retained until process exit to avoid releasing storage still read by material jobs.

A simulated owned-knife test checks definition preservation, attribute values,
world/HUD rebuild calls, vanilla reset and restoration. Actual in-game appearance
still needs verification; legacy paint-specific mesh selection remains unported.

## Automatic saved selections and native HUD names

Saved nonempty finish selections are synchronised from the complete active profile
on every render frame, including while the menu/skin page is closed. Only changed
values are queued. Profile selections are global across T/CT; local inventory
creation retains its selected side. Removed profile entries clear their overrides.
The live maintenance path detects replaced attribute lists or rebuilt first-person
models even when the item ID has not changed, and restores the saved finish.

After a finish change or restoration, the native HudWeaponSelection entry for that
owned weapon is invalidated and rebuilt, so CS2 can regenerate its weapon/finish
name. This does not overwrite the custom name tag or draw a replacement text overlay.
Both native HUD function signatures match uniquely in the installed client.

Tests cover publishing without Render/clicks, unchanged-value suppression, global
team selection, profile clears, engine attribute invalidation, new HUD models and
targeted HUD-label invalidation. The actual CS2 label remains unverified in-game.
