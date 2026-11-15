# Arctic CS2 – Player List (tab 6)

The existing tab IDs 0–5 are preserved; **Player List** is tab 6 (between World and Skin Changer in the sidebar).

## Live data and identities
- Reads connected player controllers from the existing in-process ESP scan at the normal 50 ms cadence.
- Uses the optional client schema field \`CBasePlayerController::m_steamID\`, not a hardcoded offset.
- Name, SteamID64, team and health are displayed when available. Dead players can remain in the roster.
- Players without a verified SteamID64 are visible but cannot have durable individual preferences assigned. No preference is keyed to a reused slot or pawn address.

## Individual choices
- **Ignore for targeting**: removes the selected player from aim and trigger target eligibility.
- **Prioritise for targeting**: applies a mild preference among otherwise eligible Aimbot targets, *without* bypassing FOV, team, immunity or other validation.
- **Include in selected-only ESP**: opts the player into the global selected-only visuals filter.
- **Hide this player from ESP**: suppresses ESP and chams for that player.
- **ESP: selected players only**: displays ESP/chams only for opted-in players when master Visuals/ESP is enabled.
- Individual choices live in memory for this DLL session; they are not yet persisted in a config file.

## Public statistics
- The background client accesses Leetify's documented \`GET https://api-public.cs-prod.leetify.com/v3/profile?steam64_id=...\`.
- It may return Premier rating, aim rating, preaim, reaction time, match count and an avatar URL.
- An optional Leetify key can be passed in the **ARCTIC_LEETIFY_API_KEY** environment variable, before starting the game. Do not hardcode keys.
- All fetching is asynchronous through one worker; failed/rate-limited/hidden profiles show an unavailable message. These requests involve sharing public SteamIDs with Leetify.
- Profile pictures use the existing DX11 texture loader, now permitting only selected official Steam CDN hosts. Initials appear if no profile image is available.
- **Open CSStats profile** opens the publicly known \`https://csstats.gg/player/<SteamID64>\` page; CSStats may require the user to sign in. CSStats is **not** scraped.
- A "cheater likelihood %" is **not** calculated: aggregate aim ratings and account statistics do not provide a defensible probability that a person is cheating. UI displays N/A instead of a fabricated number.

## Build and testing
- Build \`Arctic-CS2-Internal.sln\` on Windows in x64.
- Build/test in a private environment and confirm SteamIDs are populated by the schema scanner.
- Test joining, leaving, team switching, dying, selecting an individual, disabling ESP, opening Player List with ESP disabled, visual filtering, and shutdown during a slow network request.
- No Windows runtime/in-game tests were performed during the source update.

Updated areas: \`src/menu/Base_Menu.cpp\`, \`src/menu/Menu_State.hpp\`, \`src/visuals/esp/EspOverlay.cpp\`, \`src/visuals/esp/PlayerListState.hpp\`, \`src/visuals/esp/PlayerStats.hpp\`, \`src/memory/RuntimeOffsets.cpp\`, \`src/catalogue/Catalogue_Downloads.h\`.
