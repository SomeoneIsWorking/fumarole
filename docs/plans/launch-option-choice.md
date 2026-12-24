---
id: 29
title: Any of a game's launch options
status: done
created: 2026-12-23
updated: 2026-12-24
---

# Any of a game's launch options

For openSU's plan 202: games with several ways to start (the game, its settings program) offer each of them.

`library --json` and `updates --json` list, per install, the options Steam asks the player to pick from, and `launch
--option KEY` starts that one (`launch_option.cpp:offered_launch_options`; [launch.md](../launch.md), step 2).

Shown 2026-12-23 on Fedora: of 57 installs, `updates --json` lists more than one option for Hades (DirectX, Vulkan,
32-bit) and Slay the Spire's Linux build (the game, With Mods), as Steam asks for them.

2026-12-24: a described untyped entry for another program is offered too ([issue](../issues/described-second-program-not-offered.md)).
