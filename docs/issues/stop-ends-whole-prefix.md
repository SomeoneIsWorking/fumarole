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
Wine processes from another's on macOS (the processes' Windows parent chain through `winedbg`-free
`wine tasklist`-style enumeration, or a wineserver per game through separate prefixes).
