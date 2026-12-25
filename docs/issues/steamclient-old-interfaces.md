# SteamClient015 and older are not served

Status: Dust's 2012 set is served (2026-12-04); `SteamClient014` is served (2026-12-16); `SteamClient009`
(Lara Croft and the Guardian of Light) is served since 2026-12-24; its program is made for one Windows folder and ends in another ([ceg-games-need-steam](ceg-games-need-steam.md)).
LIMBO's `SteamClient010` set is served since 2026-12-24 and the
game reaches its title screen. Escape Goat's `SteamUser017`, `SteamUtils006` and
`STEAMREMOTESTORAGE_INTERFACE_VERSION011` are served (2026-12-16,
[escape-goat-no-window-umu](escape-goat-no-window-umu.md)).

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

`SteamClient014` is asked for by SteamStub, the DRM wrapped around `DevilMayCry5.exe` (`.bind`
section, entry point in it): its loader decrypts a payload that loads the steamclient named in
`ActiveProcess` and asks for `SteamClient017`, then `SteamClient014`. No owned `steam_api.dll` names
014. Its spec (`legacy_sdk_specs.h`) takes slots 0-24 from `SteamClient012`, which `SteamClient017`
repeats, and 25-29 from Guacamelee's `SteamClient015` `steam_api.dll`, whose Ghidra decompile
fetches Controller, UGC, AppList, Music and MusicRemote at 017's slots. Fedora 2026-12-16, wine-staging
11.23, `wine_run 601150 --no-cloud-upload --keep local`: the log now reads `interface
SteamClient014`, then `signed in` and the user stats from Steam. The DRM then refuses the launch:
[steamstub-load-error-3](steamstub-load-error-3.md).

LIMBO (48000, 32-bit Windows build), reported 2026-12-24 from the Mac (arm64 Wine): the game says Steam has to
be running. fumarole signs in and posts callback 1101, then logs `unknown interface version SteamClient010`.
Guacamelee (`SteamClient015`) works on the same Wine. Expected: LIMBO reaches its title screen.

LIMBO's `steam_api.dll`, disassembled: `SteamAPI_Init` takes a pipe and a user (slots 0 and 2), then
`SteamUser014` (5), `SteamFriends008` (8), `SteamUtils005` (9), `SteamMatchMaking008` (10),
`SteamMatchMakingServers002` (12), `STEAMUSERSTATS_INTERFACE_VERSION009` (14), `STEAMAPPS_INTERFACE_VERSION004` (16),
`SteamNetworking004` (17) and `STEAMREMOTESTORAGE_INTERFACE_VERSION004` (18), and fails when one is null;
`SteamAPI_Shutdown` calls slots 4, 1 and 22. The dll also names `SteamGameServer010`, `SteamGameServerStats001`,
`SteamMasterServerUpdater001` and `SteamContentServer002` for servers, whose functions `limbo.exe` does not import.

`legacy_sdk_specs.h` has the eight that were missing (010, 014, 008, 008, 009, 004, 004 and `SteamGameServer010`),
generated from the adapter dump of Valve's `steamclient.dll`; no slot is without its words. The slots above are the
ones the game's dll uses. Slot 11 of `SteamClient010` (the master server updater) stays a stub, as in 008.

`old_client_probe.exe` calls all 24 slots of `SteamClient010` by number and checks the stack after each: 24 checks,
0 failed on x86 and x64 under Wine. `steamclient_vtable_check.exe` builds all 150 versions on both.

Proven on Fedora 2026-12-24, wine-staging 11.23, `wine_run 48000 --no-cloud-upload --keep local` with a scratch
`FUMAROLE_DATA_DIR`, run `20261224-212909`: the log lists `SteamClient012` for the DRM, then the game's nine interfaces,
no `unknown interface version`; `BIsSubscribed` is true, 13 achievements read, `savegame.txt` written and read back; the
frame is the title screen ("Press any key to start"). In a new prefix the game needs Microsoft's shader compiler first:
[limbo-needs-microsoft-d3dcompiler](limbo-needs-microsoft-d3dcompiler.md). Not yet run on the Mac.

Lara Croft and the Guardian of Light (35130, 32-bit Windows build) names `SteamClient009`, `SteamUser013`,
`SteamFriends006` and `STEAMUSERSTATS_INTERFACE_VERSION007` besides versions already served; the four are generated
from the same dump, every slot with its words. Fedora 2026-12-24, wine-staging 11.23, `wine_run 35130`, run
`20261224-234322`: its ten interfaces are served, it signs in and `BIsSubscribed(35130)` is true; its copy
protection then ends it ([ceg-games-need-steam](ceg-games-need-steam.md)).

These `steam_api.dll`s predate the flat API, so their slot order has to come from decompiling the
dll's accessors rather than `flat_api.py`'s `SteamAPI_<Interface>_<Method>` exports.

## Dust

`legacy_sdk_specs.h` serves `SteamClient012`, `SteamUser016`, `SteamFriends013`, `SteamUtils005`,
`STEAMAPPS_INTERFACE_VERSION005`, `STEAMREMOTESTORAGE_INTERFACE_VERSION010` and
`SteamGameServer011`; the rest of its set was already served. `SteamContentServer002` was served
too until 2026-12-16; Valve's steamclient has no adapter for it
([legacy-specs-from-unlicensed-headers](legacy-specs-from-unlicensed-headers.md)). Every slot Dust calls was
checked against a Ghidra decompile of its `steam_api.dll` and `SteamWrapper.dll`.

Proven on Fedora 2026-12-04 with `wine_run 236090` (a scratch `FUMAROLE_DATA_DIR`, see
[fedora-wow64-wine-mono](fedora-wow64-wine-mono.md)): the log lists all 13 interfaces, signs in,
Steam acknowledges the auth session ticket and the stats load; no `unknown interface version`.
The game then stops in its own XNA code before a frame: [dust-needs-xna-redist](dust-needs-xna-redist.md).
