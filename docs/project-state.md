# Project state

Current focus: first proof (sign-in, licence list, tickets, then one native game to its title).

| Capability | State |
|---|---|
| CM connection over WebSocket (directory, hello, protobuf framing, multi, jobs) | verified: connects and answers unauthenticated service calls |
| QR sign-in (BeginAuthSessionViaQR, poll) | partial: QR written; waiting on approval |
| Refresh-token logon, licence list | missing (needs sign-in) |
| `fumarole list` | missing (needs sign-in) |
| App ownership and encrypted app tickets | missing (needs sign-in) |
| In-process `steamclient.so` | missing |
| Auth session tickets | missing |
| install / update / verify / uninstall | missing |

Baseline: Valve's Steam client on the same account.
