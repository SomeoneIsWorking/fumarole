---
id: 42
title: Resident Evil 5's SteamStub ends in "Application load error", as a 32-bit game behind its own launcher
status: resolved
symptom: a box saying "Application load err…" over a black console instead of the game
state_items: "SteamStub-wrapped games (strong mode)"
tags: steamclient, steamstub, drm, launch
created: 2026-12-28
updated: 2026-12-29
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

Cause: the same check of Valve's signature on the loaded steamclient, which `needs_signed_steamclient`
(`src/launch/steamstub_shell.cpp`) never prepared for: it asked for a 64-bit program with a `.bind` section, and looked only
at the program fumarole starts. The console's line is `Launcher.exe` printing the result of its `CreateProcess`: `res = 1` is
success, and the error beside it is a leftover.

Fixed 2026-12-29, as the user asked that day (Mac): the shell follows the program's bitness, and fumarole's steamclient in
`Launcher.exe` readies `re5dx9.exe` as that starts it (`docs/launch.md`, Games side by side). On the M2 the DRM asked for
`SteamUser017` and the ownership ticket (178 bytes), the game asked for its own interfaces, and its loading screen and the
Capcom and Dolby logos were drawn.

After the logos the game crashed in the Mac's Direct3D 9 layer, which could not read an L8 texture back
(`IDirect3DTexture9::LockRect` failed). That is the runner's, geproton-mac issue 22.

Reported again 2026-12-29 (Mac): only the launcher's console, no game. The log had `cannot load the genuine steamclient (error
193)`. The first two starts, at 14:31, were cancelled from openSU while appid 1007 was still downloading, which left its files
at full size with most of their parts unwritten and its record at "installing". `genuine_steamclient_dir`
(`src/launch/steamstub_shell.cpp`) only looked whether the files were there, so every later start used them. It now takes a
finished install only, and the launch resumes an unfinished one (`tests/steamstub_shell_test.cpp`). Checked by a start from a
hidden openSU on a copy with those same damaged files: the download was completed, the DRM asked for `SteamUser017` and the
ticket, and the title screen was drawn.

Reported a third time 2026-12-29 (Mac): openSU's window is filled by the launcher's console while the game runs. `Launcher.exe`
is a console program that only starts `re5dx9.exe` and waits. A launch can now pass over it (`FUMAROLE_PROGRAM_SWAPS`,
[launch.md](../launch.md), step 2): `re5dx9.exe` started so gets its ticket and draws, and opens no console. openSU keeps the
list of games that need it (its issue 632).
