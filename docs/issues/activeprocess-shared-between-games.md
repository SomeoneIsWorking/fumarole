---
id: 5
title: Two games in one prefix overwrite each other's ActiveProcess steamclient
status: open
symptom: a game started while another fumarole game is starting in the same prefix may load the other mode's steamclient
state_items: "SteamStub-wrapped games (strong mode)"
tags: launch, shared-prefix, steamstub
created: 2026-12-16
updated: 2026-12-16
---

# Two games in one prefix overwrite each other's ActiveProcess steamclient

Found 2026-12-16 on Fedora, reading the launcher after two `wine_run` sessions shared the prefix.

`src/launcher/main.cpp` writes `HKCU\Software\Valve\Steam\ActiveProcess` (`SteamClientDll`,
`SteamClientDll64`, `pid`) before it starts the game, and a game's steam_api reads the key later, at
`SteamAPI_Init`. HKCU is one per prefix, and every fumarole game shares one prefix. A second launcher
that starts in between overwrites the first one's values.

Before SteamStub shell mode, every launcher wrote the same paths, so only `pid` changed hands. Now
shell mode writes Valve's genuine steamclient and direct mode writes fumarole's. If the two overlap,
a direct game can load Valve's steamclient with nothing injected into it, or a SteamStub game can
load fumarole's and fail its signature check ("Application load error 3").

Expected: each game loads the steamclient its own launcher chose.

Not yet fixed. It needs two games starting at once in one prefix. Painted Wall and openSU start one
game at a time, so agents' parallel test runs hit it, players almost never. The user chose games
side by side in the one prefix (2026-12-16): [plan](../plans/concurrent-games-one-prefix.md).
