# ESP research: CS2 build 14192

The JSON files in this directory are the unmodified output of
[cs2-dumper commit 743f2f79](https://github.com/a2x/cs2-dumper/tree/743f2f79cbc9767fa3da8f5cce1b3373ad95b47d/output),
whose commit identifies game build 14192. The snapshot's entity list, local
pawn, view matrix, build number, scene-node and controller pawn offsets match
the values already used in EspOverlay.cpp. These are schema candidates, not
proof that a complete feature works. Values below are decimal byte offsets.

| Feature | Candidate data | Still needed |
|---|---|---|
| Skeleton | CSkeletonInstance.m_modelState = 320 | Verify bone-array location, stride, bone indices and pose updates in this build. |
| Weapon label | C_BasePlayerPawn.m_pWeaponServices = 4848; CPlayer_WeaponServices.m_hActiveWeapon = 96; C_EconEntity.m_AttributeManager = 4752; C_AttributeContainer.m_Item = 80; C_EconItemView.m_iItemDefinitionIndex = 442 | Validate handle resolution, object inheritance, ID mapping and unavailable/stale states. |
| Defuse kit | C_BasePlayerPawn.m_pItemServices = 4856; CCSPlayer_ItemServices.m_bHasDefuser = 72 | Validate the service pointer and the flag in game. |
| Spectator list | C_BasePlayerPawn.m_pObserverServices = 4872; CPlayer_ObserverServices.m_hObserverTarget = 76; CBasePlayerController.m_hPawn = 1724 | Validate observer pawn/controller relationships, modes and target handle serials. |
| World entities | dwGameEntitySystem_highestEntityIndex = 8480; C_BaseEntity.m_hOwnerEntity = 1312; C_BaseEntity.m_pGameSceneNode = 816 | Verify entity identity/class identification and safe enumeration, bounds and ownership; class fields alone don't identify instances. |
| Bomb | dwWeaponC4 = 38584040; dwPlantedC4 = 38590768; C_PlantedC4.m_bBombTicking = 4744; m_flC4Blow = 4792; m_flDefuseCountDown = 4824; m_hBombDefuser = 4832 | Verify pointer interpretation, dropped-versus-carried state, timer timebase and live transitions. |
| Radar | dwViewAngles = 39312904; CGameSceneNode.m_vecAbsOrigin = 200 | Validate angle conventions, rotation and scale; consider visibility and stale positions. |
| Grenade prediction | C_BaseEntity.m_vecVelocity = 1072; C_BaseEntity.m_hGroundEntity = 1328 | Needs grenade classification, initial trajectory, gravity, collision geometry and bounce physics; a velocity alone is not a reliable prediction. |
| Chams | dwGlowManager = 39206576 | Model materials/occlusion aren't provided by the existing read-only overlay. No verified read-only implementation is established. |

CS2 updates can change layouts even when field names stay the same. Keep the
existing build gate and validate data against a running matching build before
using any candidate in rendering. Do not combine this snapshot with newer offsets.

## Renderer-hook investigation

The user's reference calls for material replacement rather than the tested
render-colour tint. The public xsip/CS2-External-Chams example installs a
scene-render hook and executes injected code to create a material. Its own
README marks it outdated, and its repository has no license file. Its successor
is undergoing a hook-system rework. Neither establishes compatibility with
build 14192 or safe concurrent removal while rendering is in flight. Do not
enable or copy these hooks based only on schema offsets. An implementation
needs build-matched scene signatures and layouts, player identification,
material creation, and a proven install/disable/unhook lifecycle, including
in-flight calls, shutdown and game restart handling.

Sources: https://github.com/xsip/CS2-External-Chams and
https://github.com/xsip/PureLiquid-CS2-External

On 2026-10-29 the installed CS2 DLLs were scanned on disk (no process changes).
The old example's scene-render signature had zero matches in scenesystem.dll
and its material-creation signature had zero matches in materialsystem2.dll.
The successor uses the same scene-render signature (zero matches) and a
different material-creation signature (one file match). A byte match does not
verify a function's identity or calling convention. The renderer target and
safe lifecycle remain unverified, so no hook was integrated.
Two additional DrawObject/DrawSceneObject signatures from
https://github.com/thebloomstart/cs2-internal/blob/main/cstrike/core/hooks.cpp
were checked against the installed scenesystem.dll on 2026-10-29; neither
matched. This does not establish that external chams are impossible: it means
these candidate hook locations do not identify a target in this local build.

Further offline RTTI inspection of the installed scenesystem.dll found the
`CAnimatableSceneObjectDesc` type descriptor at RVA 0x67c438 and a candidate
virtual table at RVA 0x5e5c90. A 27-entry executable-pointer sequence follows
that table. The DLL's debug directory names scenesystem.pdb, but no matching PDB
or verified mapping from these entries to rendering methods was established.
The presence of class metadata does not prove any particular function's
signature, scene-data layout, lifetime or thread safety; none of these entries
is yet safe to hook based on this inspection alone. Reproduce the RTTI lookup
with inspect_scene_rtti.py against the installed DLL.
