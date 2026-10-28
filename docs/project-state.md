# Project state

Current focus: macOS Windows games: `install` done; next `update`, then the in-process Windows
`steamclient` under Wine.

| Capability | State |
|---|---|
| CM connection over WebSocket (directory, hello, protobuf framing, multi, jobs) | verified: connects and answers unauthenticated service calls |
| QR sign-in (BeginAuthSessionViaQR, poll) | partial: QR written; waiting on approval |
| Sign-in from the desktop client's saved login (`auth --from-steam`) | verified: recovers the refresh token from local.vdf and logs on |
| Refresh-token logon, licence list | verified: logs on, 448 licences resolved to owned apps |
| `fumarole list` | verified: 406 owned games (Half-Life 2, Team Fortress 2, Dota 2, Terraria, ...) |
| App ownership tickets | verified: well-formed, steam id and app id match, future expiry |
| Encrypted app tickets | partial: request works; Steam declines (EResult Fail) for apps with no developer-configured encrypted-ticket key |
| In-process `steamclient.so` | missing |
| Auth session tickets | missing |
| `fumarole install` (depot choice, keys, request codes, manifests, parallel chunks, flags, resume) | verified: Snakebird (357300) Windows depot, 188 files byte-identical to Valve's install of the same manifest; Terraria (105600) Windows depot, 16017 files, interrupted and resumed (1495 chunks kept); about 4 MiB/s fetched on a ~5 MiB/s line |
| `fumarole verify` | verified: 0 missing / 0 wrong on both; a flipped byte is reported and the next `install` refetches one chunk |
| CDN auth tokens (403 from third-party CDNs) | missing: fails with the 403 |
| Beta branches, encrypted branch manifests, shared-install redistributables | missing |
| update / uninstall | missing |

Baseline: Valve's Steam client on the same account.
