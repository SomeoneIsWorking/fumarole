# Project state

Current focus: macOS Windows games: `install`, `launch` and the Windows `steamclient` (x86 and x64)
under Wine done on Linux, with ownership and auth tickets answered to games; next the same run on
macOS Wine.

| Capability | State |
|---|---|
| CM connection over WebSocket (directory, hello, protobuf framing, multi, jobs) | verified: connects and answers unauthenticated service calls |
| QR sign-in (BeginAuthSessionViaQR, poll) | partial: QR written; waiting on approval |
| Sign-in from the desktop client's saved login (`auth --from-steam`) | verified: recovers the refresh token from local.vdf and logs on |
| Refresh-token logon, licence list | verified: logs on, 448 licences resolved to owned apps |
| `fumarole list` | verified: 406 owned games (Half-Life 2, Team Fortress 2, Dota 2, Terraria, ...) |
| Ownership answers to a game (`BIsDlcInstalled`, `BIsSubscribedApp`) | verified: Vampire Survivors and Upload Labs ask per DLC; answers follow the licence list (owned DLC true, others false) |
| App ownership tickets | verified: well-formed, steam id and app id match, future expiry |
| Encrypted app tickets | partial: request works; Steam declines (EResult Fail) for apps with no developer-configured encrypted-ticket key |
| Windows `steamclient.dll` / `steamclient64.dll` under Wine (`docs/steamclient.md`) | verified on Linux, Wine 11.20 and wine-staging 11.23, headless Gamescope: x86 Snakebird (357300, title menu) and Realm Grinder (610080, in game); x64 Linelith, Can of Wormholes, Vampire Survivors (title screen), Bloons TD 6 (welcome screen; on 11.23 its own out-of-date dialog, as the installed build is behind) and Upload Labs (lab). Interface sets `SteamClient017`/`019`-era, `SteamClient020` and (x64 only) `SteamClient021` |
| Interface versions the installed games ask for (`interface_scan.py`, `steamclient_vtable_check`) | verified on Fedora 2026-12-16: every installed Windows game's steam_api and wrappers scanned, 0 games with gaps, 117 versions build on x86 and x64; the pre-flat-API versions' tables come from Valve's own steamclient.dll (`adapter_specs.py`), not open-steamworks ([issue](issues/legacy-specs-from-unlicensed-headers.md)); Zuma's Revenge (`SteamClient008`) reaches its title screen ([issue](issues/unserved-interface-versions.md)) |
| SteamStub-wrapped games (strong mode) | working: Devil May Cry 5 (601150) reaches its title screen through fumarole. The launcher loads Valve's genuine signed `steamclient64.dll` (appid 1007) and injects fumarole's steamclient into the suspended game to detour the genuine `CreateInterface` to fumarole ([plan](plans/steamstub-signed-shell.md)); the DRM's signature check passes, `GetAppOwnershipTicketData` returns 184 bytes, the game's own 25 interfaces resolve through fumarole, no steamwebhelper, and the title "DEVIL MAY CRY 5 — PRESS ANY BUTTON" renders via vkd3d-proton. Under plain system Wine, D3D12 games need the DXVK/vkd3d `native` overrides (`d3d12=n;d3d12core=n;dxgi=n;d3d11=n;d3d10core=n`) that the Proton-runner path sets itself; its title comes up with no "network error" popup and no keypress since leaderboards are served (2026-12-16, [issue](issues/dmc5-network-error-popup.md)). Two games starting at once in one prefix can load each other's steamclient ([issue](issues/activeprocess-shared-between-games.md)) |
| `fumarole launch` (prefix, staging, environment, launch option from PICS, `--json`) | verified: Snakebird (357300) starts from `launch --json` in a new per-app prefix and reaches its title menu in headless Gamescope |
| macOS host build | verified on an M2 Mac (AppleClang 21, Homebrew curl): signs in, `list` shows the same 406 owned games as Linux, `install 357300 --os macos` fetched Snakebird's Mac depot (205 files, 125.3 MiB) and `verify` found 0 missing / 0 wrong |
| macOS builds of games, natively (`install --os macos`, `launch`, `steamclient.dylib`) | verified on an M2 Mac: Snakebird's macOS build replaced its Windows install (188 files removed), `launch` ran it under `steam-host` (Intel binary, Rosetta), `SteamAPI_Init` took the version check and Steam path, loaded the universal `steamclient.dylib`, signed in and got its 11 achievements (`UserStatsReceived`); a SIGTERM to `launch` ended the game and ran the exit sync |
| macOS Wine run | missing: no Wine for Apple silicon yet; a GE-Proton build for macOS is in progress (geproton-mac) |
| Native `steamclient.so` (Linux games) | missing |
| Auth session tickets | verified: Upload Labs, Bloons TD 6 and Realm Grinder get a 234-byte ticket from `GetAuthSessionTicket` and Steam acknowledges it (`ClientAuthListAck`); the `SteamUser022`+ remote identity is bound as the ticket's server secret (Bloons TD 6 passes an IP identity, Steam acknowledges) |
| DLC list (`GetDLCCount`, `BGetDLCDataByIndex`) | verified: Vampire Survivors gets its 8 DLC from app info, 6 owned per the licences |
| Stats and achievements, read (`fumarole stats`, `ISteamUserStats`) | verified: Vampire Survivors, Bloons TD 6 and Upload Labs read schema and the account's values; Vampire Survivors reads all 243 achievements in game |
| Leaderboards (`ISteamUserStats` find, entries, score, UGC) | partial: Devil May Cry 5 finds `Estimation0772` (EResult 1, 25182 entries) and downloads 100 entries from Steam; score upload and UGC are built but no game has sent one yet |
| Other users' persona names (`GetFriendPersonaName`, `RequestUserInformation`) | verified: Devil May Cry 5's 100 leaderboard entries' names arrive from Steam (100 `PersonaStateChange_t`) |
| Friends list (`GetFriendCount`, `GetFriendByIndex`, `HasFriend`, `GetFriendRelationship`, `GetFriendPersonaState`, `GetFriendGamePlayed`) | PROOF_PENDING |
| Stats and achievements, store (`StoreStats`) | partial: Upload Labs with the player's save sets 23 achievements it already has and calls `StoreStats`; nothing is dirty, so Steam answers EResult 1 without a store message; a real store has not been exercised |
| Steam Cloud sync (`fumarole cloud`, at launch and after exit, `ISteamRemoteStorage` from the local store) | verified: Vampire Survivors' `SaveData` downloaded, SHA-1 checked, read by the game; Upload Labs' unsynced local save reported as a conflict and nothing moved, `--keep cloud` backed it up and placed the cloud's three files |
| Steam Cloud upload (default; `--no-cloud-upload` turns it off) | verified on Upload Labs: game-rewritten `schematics/X.dat` and `X1.dat` uploaded after exit (change 46 to 47); a first-sync conflict on `savegame.dat` settled with `--keep local` and uploaded (48); plain `fumarole launch` waited for Wine, continued the launch's client instance at the post-exit sign-in (Steam gave the same id) and uploaded the game's new save (49); fresh downloads match the local files by SHA-1. Mirrored deletes are built but unproven: Upload Labs never removes a synced file on its own |
| Launch past another machine's pending cloud work (Steam's "Play anyway") | verified: Roboquest held by the Fedora Steam client's pending upload (EResult 108) launches with a warning and syncs ([issue](issues/launch-held-by-pending-upload.md)) |
| Proton runner through its own launcher (`--wrapper`, umu-run) | partial: Roboquest under GE-Proton11-17 loads DXVK and shows its menu; Escape Goat under umu-run with GE-Proton11-19, after `prefix start`, shows its first screen (2026-12-16); its hub not yet seen ([issue](issues/proton-runner-without-dxvk.md)) |
| Auto-Cloud files placed in the Wine prefix | verified: Upload Labs' `%WinAppDataRoaming%` files land in the prefix's `AppData/Roaming/Upload Labs` and the game reads them |
| Inventory item definitions | missing: answered as not available |
| `fumarole install` (depot choice, keys, request codes, manifests, parallel chunks, flags, resume) | verified: Snakebird (357300) Windows depot, 188 files byte-identical to Valve's install of the same manifest; Terraria (105600) Windows depot, 16017 files, interrupted and resumed (1495 chunks kept); about 4 MiB/s fetched on a ~5 MiB/s line |
| `fumarole verify` | verified: 0 missing / 0 wrong on both; a flipped byte is reported and the next `install` refetches one chunk |
| CDN auth tokens (403 from third-party CDNs) | missing: fails with the 403 |
| Shared-install redistributables (`sharedinstall` depots fetched; their install scripts run before the game) | verified on Fedora, GE-Proton11-16: Dust (236090) from a new prefix gets DirectX, Microsoft .NET 4.0 and XNA 4.0 and reaches its title screen; Celeste (504230) still reaches its title in that prefix (.NET 4.6.2 added) |
| Beta branches, encrypted branch manifests | missing |
| update | missing |
| uninstall | verified: `fumarole uninstall` on a copied install |
| Games side by side in the shared prefix (job per launch, `--stop`, ActiveProcess per game, `prefix start\|stop`) | verified on Fedora, wine-staging 11.23: two games side by side and one stopped without the other (run `20261216-120739`), a SteamStub game beside a direct one (`20261216-121052`), both launchers exit 143 after `--stop`; under umu-run with GE-Proton11-19 a second game joins the first container's wineserver (openSU's run); one display per session, a launch on another display is refused ([issue](issues/one-display-per-prefix.md)) |

Baseline: Valve's Steam client on the same account.
