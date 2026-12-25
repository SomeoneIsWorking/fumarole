---
id: 18
title: Fewer Steam logons for one game
status: done
created: 2026-12-23
---

# Fewer Steam logons for one game

For [issue 17](../issues/many-logons-refused.md): one game started from openSU logs the account on three
times, and openSU's own start twice more. With both steps it is two and one.

## 1. The launch keeps its session until the exit sync (3 to 2): built 2026-12-25

`cli/launch_session.*` holds the session `cli/launch_command.cpp:launch_app` signs in, and
`cli/cloud_command.cpp:cloud_files` does the exit sync on it. A connection lost during the game (hours, a
suspended machine, a CM restart) falls back to a new logon with the launch's client instance.

The session's reader thread (`cm/reader_thread.*`) blocks the stop signals, so openSU's close still
reaches the launch; the connection's socket closes in the game; and a child started beside the thread
gets its program and environment made before the fork (`platform/program.*`, `tests/child_start_test.cpp`).

Shown against Steam on 2026-12-25 with Snakebird, started from a hidden openSU on Fedora:

- A session stayed up for 26 minutes beside a game's own for 25, and answered at both ends.
- With this step, a 10-minute game made two logons: the launch's at 15:25:02 and the game's at 15:25:18.
  openSU closed the game, and the exit sync and exit signal went out on the first session within 2 s.

Not shown: the fallback after a connection Steam or the network really dropped.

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
