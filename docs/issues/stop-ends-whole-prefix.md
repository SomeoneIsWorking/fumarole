---
id: 7
title: Stopping one game ends every game in the shared prefix
status: resolved
symptom: stopping one fumarole game ends another running in the same prefix
state_items: "Games side by side in the shared prefix"
tags: launch, shared-prefix, wine
created: 2026-12-08
updated: 2026-12-16
---

# Stopping one game ends every game in the shared prefix

Reported 2026-12-08 by runner-mac (Mac, relayed by mac-rc): stopping Dust (236090) at 18:50:20 UTC
ended runner-mac's Zuma's Revenge run in the same prefix 18 ms later.

Cause: `src/launch/wine_launch.cpp:end_wine_session` runs `wineserver -k` for the prefix when a
game stops, and every Windows game shares fumarole's one prefix, so it ends whatever else runs
there. It does so because on macOS no cgroup holds a game's processes: Wine double-forks each one
and wineserver calls setsid, so the game's process group alone leaves them running.

Expected: stopping a game ends that game's processes; `wineserver -k` only when nothing else runs
in the prefix.

Not yet fixed. Painted Wall runs one game at a time, so a player meets this only with a second
fumarole game started outside it (as runner-mac's test was). The fix needs a way to tell one game's
Wine processes from another's on macOS: the Windows process tree under the game's own process, or
a prefix (and so a wineserver) per game.

Seen again 2026-12-16 on Fedora, in the maintainer tool: `tools/fumarole_tools/wine_run.py` cleanup
runs `wineserver -k` and SIGKILLs every process carrying the prefix's `WINEPREFIX`, which includes
other runs' Gamescope, since `wine_run` gives Gamescope the launch environment. DMC5 run
`20261216-111910`'s cleanup killed Snakebird run `20261216-111848` (Gamescope -9). Bloons TD 6 run
`20261216-112249`'s cleanup killed another session's DMC5 run `20261216-112255`. Agents running
games in parallel through `wine_run` spoil each other's runs. Until this is fixed, run one game at a
time per prefix.

The user chose games side by side in the one prefix, not a prefix per game (2026-12-16):
[plan](../plans/concurrent-games-one-prefix.md).

## Resolution (2026-12-16)

Each launch now runs in its own Windows job object, and a stop ends that job only
(`launcher/launch_job.*`, `fumarole-launch.exe --stop <token>`). `wine_launch.cpp` no longer runs
`wineserver -k`, and `wine_run` stops its own game through its `stop_command` and kills only its own
Gamescope. Proven by run `20261216-120739` (plan `concurrent-games-one-prefix.md`).
