# Project state

Current focus: first proof (sign-in, licence list, tickets, then one native game to its title).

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
| install / update / verify / uninstall | missing |

Baseline: Valve's Steam client on the same account.
