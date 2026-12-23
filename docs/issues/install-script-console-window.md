---
id: 27
title: A redistributable's install script shows a black console window before the game
status: resolved
symptom: a black box titled cmd.exe opens first, and openSU takes it for the game's window
state_items: ""
tags: launch, redistributables, window
created: 2026-12-23
updated: 2026-12-23
---

# A redistributable's install script shows a black console window before the game

Seen 2026-12-23 on Fedora through openSU with Hello Neighbor (521890): the first window of the launch
was `conhost.exe`'s, for the `cmd.exe` that runs a Visual C++ script. openSU then logged the game as
running, so a script that failed left the player without a reason.

Cause: `launcher/install_scripts.cpp:run_process` started the script's process with a console of its
own. It now starts with `CREATE_NO_WINDOW`.

Shown on Fedora with Risk of Rain 2 and Visual C++ 2019's script, the visible windows listed each
second: before, `cmd.exe`, `vc_redist.x86.exe` and `vc_redist.x64.exe`; after, none until the game's.
