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

## Pieces

To be designed after hearing from the openSU agent.

1. Stop one game's processes only, then `wineserver -k` only if no other launcher is live in the
   prefix.
2. Each game loads the steamclient its own launcher chose, whatever else starts at the same time.
3. `wine_run` stops only its own run.

Proof: two games started together in the prefix, each reaching its menu, then stopping one leaves
the other running.
