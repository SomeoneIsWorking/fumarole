---
id: 18
title: Fewer Steam logons for one game
status: open
created: 2026-12-23
---

# Fewer Steam logons for one game

For [issue 17](../issues/many-logons-refused.md): one game started from openSU logs the account on three
times, and openSU's own start twice more. None of the three can be dropped without another session
taking over its work. Decided by openSU's coordinator on 2026-12-23: step 2 is built now, and step 1
waits for a real run that shows two sessions of the account side by side for a whole game.

## 1. The launch keeps its session until the exit sync (3 to 2): waits for that run

`cli/launch_command.cpp:launch_app` signs in, prepares and signs out before Wine starts, then
`cli/cloud_command.cpp:cloud_files` signs in again as the same client instance. The process waits for the
game anyway, so it can hold the first session and do the exit sync on it. The cloud sees the same
client instance, launch intent and exit signal as now.

What has to be right first:

- Stop signals: the session has a reader thread (`cm::Client`), and a SIGTERM taken by it never
  interrupts the `waitpid` in `WineLauncher::run`, so openSU's close would be lost. The reader
  thread has to block `kStopSignals`.
- The game must not inherit the connection's socket: close-on-exec.
- `fork` now happens beside another thread, so the child may only call async-signal-safe functions.
  `setenv` there gives way to an environment built before the fork.
- A connection lost during the game (hours, a suspended machine, a CM restart) falls back to today's
  logon with the launch's client instance.
- The install record is read again after the game, as now.

The run has to show that the launch's session and the game's stay up side by side for a
whole game, before anything here is built. Two sessions with their own logon IDs do so for a listing's length
([issue](../issues/second-logon-ends-first.md)); a long game beside one has not been watched.

`launch --json` with `cloud --exited` stays at two logons besides the game's: two processes. openSU
does not use it.

## 2. One command for openSU's start (2 to 1): built 2026-12-23

`library --json` (`cli/library_command.*`) prints `{"owned":[...],"updates":[...]}` from one session, each
part as `list --json` and `updates --json` print it. openSU asks it at its start and at the player's
refresh; the half-hourly update check stays `updates`.

openSU pins no fumarole: it runs the one on PATH. One without the command answers with its usage and
exit status 2, before any logon. openSU then says that fumarole is too old, keeps the last list and the
installed games, and has no second way to ask. So the two are installed together, fumarole first.

Not yet run against Steam.

## 3. A resident session: not proposed

One fumarole process per account could serve the listings, the launches and the games' steamclients,
for no logon per game. It needs a protocol from inside Wine to the host for everything the
steamclient asks (tickets, stats, friends, connect tokens), an owner for the process's lifetime, and
one lost connection would reach every running game. Steps 1 and 2 give 3 logons for an openSU start
and one game instead of 5, without it; step 2 alone gives 4.
