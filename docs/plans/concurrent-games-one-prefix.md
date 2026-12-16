---
id: 6
title: Games run side by side in the one shared prefix
status: done
created: 2026-12-16
---

# Games run side by side in the one shared prefix

## The request

The user, 2026-12-16 (Fedora, through the fumarole session), choosing between enforcing one game per
prefix, giving each game its own prefix, or leaving it: neither. Games should run at the same time
in the same shared prefix. The openSU agent likely knows how to do this, so ask it.

## What breaks today

Every fumarole Windows game shares one prefix, so one wineserver and one HKCU.

- Stopping one game ends all of them. `launch/wine_launch.cpp:end_wine_session` and `wine_run`'s
  cleanup run `wineserver -k`, and `wine_run` also SIGKILLs every process carrying the prefix's
  `WINEPREFIX` ([issue](../issues/stop-ends-whole-prefix.md)).
- Games starting together swap steamclients. `launcher/main.cpp` writes the one
  `HKCU\...\ActiveProcess` key, and since SteamStub shell mode, direct and shell launchers write
  different paths ([issue](../issues/activeprocess-shared-between-games.md)).

## Constraints

- Works on Linux and macOS (no cgroups on macOS) and for x86 and x64 games.
- Wine's shared processes (wineserver, services.exe, explorer.exe) outlive any one game; the prefix's
  session ends only when no game is left.

## What openSU does (its coordinator, 2026-12-16)

openSU runs one game at a time (`src/app/game_launch.*`), so it has nothing to copy. Each launch is
held in a systemd user scope or keeper subreaper on Linux, a Job Object on Windows, and a process
group on macOS (`src/launch/containment.hpp`). Stopping a game also runs `wineserver -k` on the
prefix (`src/library/wine.cpp`, `serverStop`). wineserver, services.exe and explorer.exe start from
the first game's wine and land in that game's scope. openSU never writes ActiveProcess.

## openSU's side (its agent, 2026-12-16)

openSU holds each launch in a systemd scope and stops a game by SIGTERM to its whole cgroup, then
SIGKILL after 5 s. A Wine job cannot move processes out of a cgroup, so the shared processes must
start in a prefix-wide scope openSU makes: it runs `fumarole prefix start` there before a fumarole
Windows launch and `fumarole prefix stop` after the last game in the prefix ends.

## Design as built

Contract and checks: `docs/launch.md`, Games side by side in the shared prefix.

- Job per launch (`launcher/launch_job.*`). The launcher asks for the desktop first, so explorer
  starts outside the job, then joins a new `KILL_ON_JOB_CLOSE` job that its install scripts, game
  and the game's children inherit. Wine never starts wineserver, services.exe or their services
  from inside it: wineboot starts them from the session's first process before any launcher
  code runs, and `win32u` starts explorer from whoever first asks for the desktop, inheriting that
  process's job, with no breakaway (`dlls/win32u/winstation.c:get_desktop_window`,
  `server/process.c`).
- Stop: `fumarole-launch.exe --stop <token>` sets that launch's event; the launcher terminates its
  job. `fumarole launch` on SIGTERM runs it, and kills its Wine child if it fails. No `wineserver -k`
  in `launch` or `wine_run` any more: wineserver ends by itself once only Wine's system processes
  are left, or at `prefix stop`.
- ActiveProcess per game, chosen over the reader-writer lock: a lock cannot protect a running
  direct game that reads the key late, while a SteamStub game already has fumarole injected
  before its DRM runs. Every launcher writes fumarole's paths; only the SteamStub game's own
  process sees the genuine path, through `RegOverridePredefKey` onto a per-pid view until its DRM
  first calls in. `pid` passes to another live launcher when its owner ends.
- `fumarole prefix start|stop` for openSU's prefix scope, with `fumarole-launch.exe --hold-prefix`
  holding the session.

## Progress

- Pieces 1 and 3 done 2026-12-16 on Fedora (wine-staging 11.23): run `20261216-120739`
  (`wine_run 960090 --alongside 357300 --stop-first-at 30 --seconds 90`): Bloons TD 6 and Snakebird
  side by side, Bloons TD 6 stopped through `--stop` (launcher 143), Snakebird still on its title
  at the end with explorer, services and wineserver up. `fumarole launch` under SIGTERM: run
  `20261216-121610`, stop exited 0, Wine 143, exit sync sent.
- Piece 2 done: run `20261216-121052`, Devil May Cry 5 (SteamStub shell) passes its DRM through its
  view and renders the Capcom logo while Snakebird, started 25 s later, loads fumarole's
  steamclient (`SteamClient017`) and outlives DMC5's stop.
- `prefix start|stop`: up in 2 s, a second start reports ready with one holder, stop ends the
  session in 0.2 s.
- Proton through `--wrapper umu-run` done, shown in openSU's run on 2026-12-16 (its coordinator's
  report): a second game started through umu-run with GE-Proton11-19 joined the first container's
  wineserver; the second game's scope had no wineserver of its own. Games and the holder get
  `PROTON_VERB=run`.
- [One display per prefix](../issues/one-display-per-prefix.md) is Wine's design; a launcher on
  another display is refused since [the `--stop` miss](../issues/stop-missed-launch.md), which it
  caused. Both launchers report 143 after `--stop`.
- Holder check (openSU's question, 2026-12-16): after `--hold-prefix`, a 45 s idle gap and a launch
  in its own systemd scope, wineserver, services and explorer kept their PIDs and the scope held
  only `start.exe`, the launcher and the game (scratch prefix, `notepad.exe`).
