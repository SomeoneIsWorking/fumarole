---
id: 30
title: A game's achievements are kept on disk for openSU
status: in-progress
created: 2026-12-23
---

# A game's achievements are kept on disk for openSU

openSU shows a game's achievements (its plan 99) from the files the Steam client keeps, and a game played
through fumarole changes none of them. fumarole keeps the same two files of its own in `<data>/stats`, written
when the game's stats are loaded and after each store ([stats](../stats.md)).

- 2026-12-23: built, with a test of the files. Left to show: `fumarole stats 960090` writes both, openSU's reader
  lists what the command prints, and an achievement unlocked in a game changes the values file.
