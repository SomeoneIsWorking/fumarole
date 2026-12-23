---
id: 13
title: In a fresh prefix, Devil May Cry 5's run ends while DXSETUP installs, and the game never starts
status: resolved
symptom: wine_run of 601150 in a new prefix prints "gamescope exited early" about 30 s in; no fumarole.log
state_items: "SteamStub-wrapped games (strong mode)"
tags: launch, redistributables, directx, gamescope, wine
created: 2026-12-16
updated: 2026-12-23
---

# In a fresh prefix, Devil May Cry 5's run ends while DXSETUP installs, and the game never starts

Seen 2026-12-16 on Fedora, wine-staging, in a new scratch prefix (`FUMAROLE_DATA_DIR` under
`scratch/friends`), runs `20261216-201723` and `20261216-201810`, with `wine_run.py 601150` and the
D3D12 native overrides.

- `fumarole-launch` runs the vcredist 2017 x86 script and then `DXSETUP.exe /silent`.
- `C:\windows\DirectX.log` stops mid-install at the XAudio2 inf. Then the headless Gamescope's
  Xwayland reports "failed to read Wayland events: Connection reset by peer", and the run ends
  about 30 s in.
- No hasrunkey is written (`HKLM\Software\Valve\Steam\Apps\CommonRedist\DirectX\Jun2010` is absent),
  so the next launch runs both redistributables again and ends the same way.
- The shared prefix, where DXSETUP ran long ago, starts the game.

Before that, a prefix whose wineserver was killed with the tool's shell kept no `.reg` files. Its
vcredist rerun then failed with 0x800401F3. `friends_probe.py` now waits for `wineserver -w`.

## Cause

Wine's server crashed, not Gamescope: `coredumpctl` has a `wineserver` SIGSEGV at the end of each of
these runs, in Wine 11.23's `server/handle.c:close_handle`. Every way out of `launcher/main.cpp:run_game`
closed the last handle of the launch's own `KILL_ON_JOB_CLOSE` job. Closing it ends the job's
processes, the caller among them, and the server then writes to the caller's freed handle table.

The crash took the registry with it, unwritten, which is why no `hasrunkey` was found and both
redistributables ran again. So DXSETUP was not what failed: `DirectX.log` ends at that same XAudio2 line
when it succeeds. What ended the launcher that early was not kept; a new prefix has no VKD3D-Proton,
without which this game ends in its Direct3D 12 start (plan 2).

## Fix

The launcher keeps its job's handle until the process ends (133c011, made for issue 16).

Shown 2026-12-23 on Fedora, Wine 11.23, new prefix: Visual C++ 2022, 2015 and 2017 and DXSETUP ran, the
game's process started and its DRM reached fumarole (without an account, so it stopped at its own Steam
error). The stop ended it, the four `hasrunkey`s are in the registry and no server crashed.
