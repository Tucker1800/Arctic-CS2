# Explicit skin application and native materials

Gallery browsing, wear/seed edits, preset loads and loading local-inventory.txt
never activate a finish or equip an item. Apply is the only publisher of a live
selection. Restore removes it and restores the weapon's original item identity.
Selections are session-only. A native loadout change clears existing overrides. Native inventory copies can still be added/removed
explicitly through Inventory; saved copies load without auto-equipping.

The material path now creates a local economy item with the existing native
attribute setters. It applies that item's real ID high/low parts and local
account ID, and invalidates the cached shared-object pointer at item-view +0x1e0.
It no longer fabricates game attribute vectors, forces ID-high to -1, clears
the networked attribute vector or zeros item-view +0x200. Native original
attribute storage remains untouched. This avoids mixing a real inventory
identity with fabricated fallback attributes. A failed native refresh restores
the original item and clears that selection rather than retrying every frame.

The material call has eight arguments. The previous declaration supplied only
seven, leaving the eighth argument uncontrolled. The corrected call supplies
the same default values as the inspected native caller, including the final
true flag and an empty suffix string. It refreshes world and first-person
models, and retries the first-person model when it first becomes available.

Backups are scoped to the weapon pointer, definition and applied ID. Entity
replacement establishes a new baseline instead of restoring an old item into
it. Dropping a weapon restores its original identity. Temporary economy items
remain alive until cleanup so material references do not point at deleted items.

## Evidence and support

Supported skin-runtime build: 14194. Build 14193 is no longer accepted without
verification of its material call and item layout. No game files are modified.

Inspected installed client.dll SHA-256:
`D618BBF8E6AFB36BAA09B3A282035996A88300458C55D2AA5CB81F0495C0EC54`.
The local steam.inf reports patch 1.41.9.4, source revision 11191540.
The uniquely matched material function is RVA 0xe453d0. Native calls at RVAs
0xe520fe and 0xe53ee9 supply four register arguments plus stack arguments at
caller rsp+0x20, +0x28, +0x30 and +0x38. The last flag is read in the callee.
The shared-object getter at RVA 0x1194010 reads the cached pointer at +0x1e0,
the disallow flag at +0x1e9, and ID-high/low at +0x1d0/+0x1d4.
These observations support the call/identity correction; they do not prove the
final rendered finish is correct in a running match.

## Validation and limits

Skin_Runtime_Test uses simulated weapon memory and a fake native inventory to
check explicit activation, identity/account assignment, all eight call
arguments, untouched attribute storage, restoration, dropped weapons, stale
entity handling, failed creation/refresh and independent T/CT requests.
Skin_Selection_Sync_Test now checks explicit Apply/Restore rather than automatic
profile publication. Embedded_Assets_Test checks original-resolution assets.
The isolated DX11 host checks the menu, resize, renderer state and unload.

Actual CS2 material appearance remains unverified. This path does not swap a
weapon/knife to another model: applying another knife model is blocked with a
status message. Gloves and agents are not implemented by the owned-weapon
material path. The menu reports waiting when a matching weapon is not held.
The catalogue's original images are up to 256 pixels; previews no longer
enlarge them beyond their native pixel size. No runtime image fetching has been introduced.

Restart CS2 before testing this release so fields altered by the old DLL are
reconstructed by the game. Preview a finish, press Apply, then test Restore.
