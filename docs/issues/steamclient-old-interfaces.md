# SteamClient015 and older are not served

Status: Dust's 2012 set is served (2026-12-04); `SteamClient014` (Guacamelee!, Devil May Cry 5), `SteamClient009`
(Lara Croft and the Guardian of Light) and `SteamUser017` (Escape Goat) are open.

`steamclient.dll` served `SteamClient017` and newer. Games built on older SDKs stop at
`SteamAPI_Init`: Guacamelee! Super Turbo Championship Edition (275390) asks for `SteamClient014`
(its `steam_api.dll` names `SteamClient015`), logs `unknown interface version SteamClient014` and
exits with 53.

Dust: An Elysian Tail (236090, Windows build, on the Mac 2026-11-28) stopped the same way:
`unknown interface version SteamClient012`, then Wine exits 0 with no game window. The user's
report on the Mac: Dust "did not start".

Other owned Windows games on older SDKs, by the `SteamClient` string in their `steam_api.dll`:
Borderlands 2 and Gatling Gears (`SteamClient012`), Lara Croft and the Guardian of Light
(`SteamClient009`).

Escape Goat (251370, Windows build, Fedora 2026-12-04) gets `SteamClient012` and then logs
`unknown interface version SteamUser017`. Celeste (504230) logs
`unknown interface version STEAMHTMLSURFACE_INTERFACE_VERSION_003` and runs on without it.

Devil May Cry 5 (601150, Windows build, Fedora 2026-12-16, reported by the `fedora` session for
the user, who wants it launched through fumarole): the steamclient serves `SteamClient017`, then
logs `unknown interface version SteamClient014`, and the game exits a few seconds after start
(`wine_run 601150` under wine-staging 11.23). Expected: it reaches its title screen.

These `steam_api.dll`s predate the flat API, so their slot order has to come from decompiling the
dll's accessors rather than `flat_api.py`'s `SteamAPI_<Interface>_<Method>` exports.

## Dust

`legacy_sdk_specs.h` serves `SteamClient012`, `SteamUser016`, `SteamFriends013`, `SteamUtils005`,
`STEAMAPPS_INTERFACE_VERSION005`, `STEAMREMOTESTORAGE_INTERFACE_VERSION010`, `SteamGameServer011`
and `SteamContentServer002`; the rest of its set was already served. Every slot Dust calls was
checked against a Ghidra decompile of its `steam_api.dll` and `SteamWrapper.dll`.

Proven on Fedora 2026-12-04 with `wine_run 236090` (a scratch `FUMAROLE_DATA_DIR`, see
[fedora-wow64-wine-mono](fedora-wow64-wine-mono.md)): the log lists all 13 interfaces, signs in,
Steam acknowledges the auth session ticket and the stats load; no `unknown interface version`.
The game then stops in its own XNA code before a frame: [dust-needs-xna-redist](dust-needs-xna-redist.md).
