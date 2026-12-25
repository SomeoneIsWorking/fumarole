---
id: 40
title: launch --json changes the shared prefix, and nothing in --help says so
status: resolved
symptom: "`fumarole launch <appid> --json`, taken for read-only, updated the shared prefix and joined its user folders"
state_items: ""
tags: launch, prefix, cli
created: 2026-12-25
updated: 2026-12-25
---

# launch --json changes the shared prefix, and nothing in --help says so

Reported 2026-12-25 by an agent that ran it on Fedora to read a game's command.

`--json` is a launch whose last step, running the game, is left to the caller: the prefix is made or
updated for the Wine, the user's folders are joined, the programs staged, the cloud synced and Steam told
that a game starts here. The command it prints works only after that, and `tools/fumarole_tools/wine_run.py`,
its one caller, runs it as printed. openSU does not use it: it runs `fumarole launch` and `fumarole prefix start`.

Settled: it stays so, and `--help`, the README and `docs/launch.md` say it. A second mode that only prints would
show a command that may not work, and nothing needs one. A game's launch options are listed
without any change by `library --json`; a trial belongs in a folder of its own (`FUMAROLE_DATA_DIR`).

The folder the join leaves, `<login>.before-joined`, is meant to stay (`docs/launch.md`, Prefix): fumarole
deletes nothing of a player's user folder.
