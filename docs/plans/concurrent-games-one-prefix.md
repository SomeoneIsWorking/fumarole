---
id: 6
title: Games run side by side in the one shared prefix
status: planned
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

## Design direction (not built)

- Stop: the launcher puts everything it starts (redistributable installers and the game) in one
  Windows job object, inside Wine, so the same code works on every OS. A stop is a named event the
  host sets (`fumarole-launch.exe --stop <token>`, with the token passed in the environment); the
  launcher then calls `TerminateJobObject`. No `wineserver -k`, because wineserver ends its session
  by itself once only Wine's system processes are left. The launcher should start explorer.exe
  (`GetDesktopWindow`) and services.exe before the game, so they are not in the game's job.
  Unchecked: whether Wine starts them with breakaway. `dlls/kernelbase/process.c` is the place to
  read.
- ActiveProcess: a reader-writer lock across launches. Direct launches share it, because they all
  write the same paths. A shell launch takes it exclusively from writing Valve's path until its
  game's first `CreateInterface` reaches fumarole (a named event per token), then restores
  fumarole's paths. On exit, a launcher hands `pid` to another live launcher. Injecting into direct
  games so each answers its own registry reads was rejected: injecting into every game risks
  anti-cheat and touches games that work today.
- `wine_run` stops only its own run through the same `--stop`, with no prefix-wide kill.

Next step: read Wine's job inheritance for explorer.exe and services.exe, then build the stop piece
first and prove it with two games started together, stopping one.

## Pieces

1. Stop one game's processes only, then `wineserver -k` only if no other launcher is live in the
   prefix.
2. Each game loads the steamclient its own launcher chose, whatever else starts at the same time.
3. `wine_run` stops only its own run.

Proof: two games started together in the prefix, each reaching its menu, then stopping one leaves
the other running.
