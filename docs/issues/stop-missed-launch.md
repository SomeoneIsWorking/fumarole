---
id: 9
title: --stop found no launch while another run shared the prefix
status: resolved
symptom: wine_run prints "stop: launcher --stop exited 3 ... (error 2)" though the game's launcher runs
state_items: "Games side by side in the shared prefix"
tags: launch, shared-prefix
created: 2026-12-16
updated: 2026-12-16
---

# --stop found no launch while another run shared the prefix

Seen 2026-12-16 on Fedora in runs `20261216-115448`, `20261216-115625` and `20261216-120328`:
`fumarole-launch.exe --stop <token>` could not open `fumarole-stop-<token>` (error 2). Each run
overlapped another `wine_run` in the prefix, which has its own Gamescope and display.

Reproduced in a scratch prefix: Bloons TD 6 in one `wine_run`, Hollow Knight in a second started
40 s later. Bloons TD 6's stop worked; when its Gamescope then ended, Hollow Knight's stop missed
(runs `20261216-123237`, `123317`). The same with two launchers running `notepad.exe` on two
headless Gamescopes.

Cause: the session's shared processes (wineserver, services.exe, explorer.exe) are double-forked by
Wine and adopted by the nearest child subreaper, the `gamescopereaper` of whichever run brought the
session up. When that run's Gamescope ends, its reaper kills them; the other run's `--stop` then
starts a fresh wineserver that has none of its launch's named objects, and its game has already
lost its session. Overlapping runs on two displays cannot share a session anyway
([one display per prefix](one-display-per-prefix.md)).

Fixed in `launcher/session_display.*`: the session's first launcher or holder records its
`DISPLAY` in a volatile key, and a launcher or holder on another display is refused with exit 4
before it touches the desktop. Proof (scratch prefix, notepad): the second launcher on another
Gamescope printed "this prefix's Wine session runs on display :2; a game on display :3 cannot join
it" and exited 4, the first one's `--stop` exited 0 and it exited 143. openSU starts the session
with `fumarole prefix start` in its own scope, outside every game's container, so a game's end
never takes the session with it.

Also fixed: after `--stop`, the 64-bit launcher (Devil May Cry 5) reported exit status 0 where the
32-bit one reports 143. Wine's `TerminateJobObject` kills the calling process from the server,
which loses a 64-bit process's code; `LaunchJob::end` now ends the job's other processes, then
itself with `TerminateProcess`. Both launchers exit 143 after `--stop` (scratch prefix, notepad).
