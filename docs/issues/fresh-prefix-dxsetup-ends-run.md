---
id: 13
title: In a fresh prefix, Devil May Cry 5's run ends while DXSETUP installs, and the game never starts
status: open
symptom: wine_run of 601150 in a new prefix prints "gamescope exited early" about 30 s in; no fumarole.log
state_items: "SteamStub-wrapped games (strong mode)"
tags: launch, redistributables, directx, gamescope, wine
created: 2026-12-16
updated: 2026-12-16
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

Cause not yet traced: whether Gamescope crashes during DXSETUP or the run's process tree is ended,
and by what.
