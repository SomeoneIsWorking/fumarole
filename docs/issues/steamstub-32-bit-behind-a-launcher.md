---
id: 42
title: Resident Evil 5's SteamStub ends in "Application load error", as a 32-bit game behind its own launcher
status: open
symptom: a box saying "Application load err…" over a black console instead of the game
state_items: "SteamStub-wrapped games (strong mode)"
tags: steamclient, steamstub, drm, launch
created: 2026-12-28
updated: 2026-12-28
---

# Resident Evil 5's SteamStub ends in "Application load error", as a 32-bit game behind its own launcher

Reported 2026-12-28 on the Mac (M2 MacBook Air) with a picture: once its redistributables were in, Resident Evil 5 (21690)
showed a console saying `res = 1, err = 0x00000057, Invalid parameter.` and SteamStub's error box, no game. The box is cut
off by openSU's window (openSU issue 599), so its error number is not known.

What is known:

- `re5dx9.exe` is 32-bit and its entry is in a `.bind` section, so it is wrapped by SteamStub. Steam starts `Launcher.exe`,
  which has no `.bind` and starts `re5dx9.exe` itself.
- fumarole's steamclient loaded in the game, was asked for `SteamClient017` and `SteamClient014`, signed in and answered the
  user stats. Then its log stops, with no pipe and no ownership ticket asked for, the same place as in
  [steamstub-load-error-3](steamstub-load-error-3.md).
- The signed shell that solved that one was not used: `src/launch/steamstub_shell.cpp` takes only a 64-bit program with a
  `.bind` section, and it is asked about the program fumarole starts, here `Launcher.exe`.

Likely cause, by that match: the same check of Valve's signature on the loaded steamclient. A fix needs the shell for 32-bit
games and for a game its launcher starts. The error number, once the box can be read, says whether it is that check (3).
Where the console's line comes from is not known.

Recorded only, as the user asked on 2026-12-28 (Mac): no fix is started.
