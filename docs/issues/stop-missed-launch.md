---
id: 9
title: --stop found no launch while another agent's run shared the prefix
status: open
symptom: wine_run prints "stop: launcher --stop exited 3 ... (error 2)" though the game's launcher runs
state_items: "Games side by side in the shared prefix"
tags: launch, shared-prefix
created: 2026-12-16
updated: 2026-12-16
---

# --stop found no launch while another agent's run shared the prefix

Seen 2026-12-16 on Fedora in runs `20261216-115448`, `20261216-115625` and `20261216-120328`:
`fumarole-launch.exe --stop <token>` could not open `fumarole-stop-<token>` (error 2) while the
launcher with that token ran. Each run overlapped another session's run in the prefix or a game on
another display (`one-display-per-prefix.md`). With the prefix to itself, every stop worked: a
scratch prefix, the shared prefix with `ping.exe`, runs `20261216-120644`, `120739`, `121052` and
`121610`.

Not understood yet. Next: reproduce with two runs on one display and log the named objects
(`WINEDEBUG=+sync`) when it misses. `fumarole launch` covers a miss by killing its Wine child,
whose job then ends the game.

Also seen: after `--stop`, the 64-bit launcher (DMC5) reported exit status 0 to its Unix parent where
the 32-bit one reports 143.
