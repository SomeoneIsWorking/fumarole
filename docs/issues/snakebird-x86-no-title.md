---
id: 4
title: Snakebird (x86) no longer reaches its title menu under Wine 11.23
status: open
symptom: Snakebird starts and opens its GL swapchain, then either Gamescope dies with -9 before the frame or the frame is black
state_items: "Windows `steamclient.dll` / `steamclient64.dll` under Wine"
tags: launch, wine, x86, opengl, regression
created: 2026-12-16
updated: 2026-12-16
---

# Snakebird (x86) no longer reaches its title menu under Wine 11.23

Raised 2026-12-16 on Fedora by the user, after this session waved Snakebird's failure off as
environmental without tracing it. Snakebird's title menu is a verified capability (project-state,
Wine 11.20), so this is treated as a possible regression until shown otherwise.

Observed, wine-staging 11.23, headless Gamescope, `wine_run 357300 --no-cloud-upload --keep local`:

- 11:18:48, `--seconds 70`: fumarole's steamclient loads, signs in (447 licences), serves
  `SteamClient017`; `Snakebird.exe` creates its swapchain through Wine WGL; Gamescope then exits
  early with -9 and no frame. No `err:`, fault or backtrace in `wine.log`.
- 11:21:29, `--seconds 45`: the run lasts to its deadline and the frame is black.

Expected: the title menu, as under Wine 11.20.

Not yet known:

- whether a 45 s frame was simply too early (load time under 11.23 not measured);
- what sent SIGKILL to Gamescope in the first run; another session's run in the shared prefix
  (see `stop-ends-whole-prefix.md`) is not excluded;
- whether the prefix changed under it: since the verification, a Proton run put DXVK and
  vkd3d-proton into `system32`, and the system Wine moved 11.20 -> 11.23;
- whether the 32-bit launcher (`fumarole-launch.exe`, rebuilt with the SteamStub work) matters;
  its normal path is unchanged in source, but that is not runtime proof.

Next: a single run with the prefix to itself, long enough to cover load, with `+seh` and the
launcher's own log, then bisect the prefix change (DXVK files, Wine version) only if that run
still fails.
