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
| Windows `steamclient.dll` / `steamclient64.dll` under Wine (`docs/steamclient.md`) | verified on Linux, Wine 11.20, headless Gamescope: x86 Snakebird (357300, title menu) and Realm Grinder (610080, in game); x64 Linelith, Can of Wormholes, Vampire Survivors (title screen), Bloons TD 6 (welcome screen) and Upload Labs (lab). Interface sets `SteamClient017`/`019`-era, `SteamClient020` and (x64 only) `SteamClient021` |
| `fumarole launch` (prefix, staging, environment, launch option from PICS, `--json`) | verified: Snakebird (357300) starts from `launch --json` in a new per-app prefix and reaches its title menu in headless Gamescope |
| macOS host build and Wine run | missing |
| Native `steamclient.so` (Linux games) | missing |
| Auth session tickets | verified: Upload Labs, Bloons TD 6 and Realm Grinder get a 234-byte ticket from `GetAuthSessionTicket` and Steam acknowledges it (`ClientAuthListAck`); the `SteamUser022`+ remote identity is not yet bound |
| `fumarole install` (depot choice, keys, request codes, manifests, parallel chunks, flags, resume) | verified: Snakebird (357300) Windows depot, 188 files byte-identical to Valve's install of the same manifest; Terraria (105600) Windows depot, 16017 files, interrupted and resumed (1495 chunks kept); about 4 MiB/s fetched on a ~5 MiB/s line |
| `fumarole verify` | verified: 0 missing / 0 wrong on both; a flipped byte is reported and the next `install` refetches one chunk |
| CDN auth tokens (403 from third-party CDNs) | missing: fails with the 403 |
| Beta branches, encrypted branch manifests, shared-install redistributables | missing |
| update / uninstall | missing |

Baseline: Valve's Steam client on the same account.
