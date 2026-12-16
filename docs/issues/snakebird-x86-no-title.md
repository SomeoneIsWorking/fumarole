---
id: 4
title: Snakebird (x86) title menu doubted under Wine 11.23; both runs were spoiled by another run in the prefix
status: resolved
symptom: Snakebird starts and opens its GL swapchain, then Gamescope is killed (-9) or the frame is black
state_items: "Windows `steamclient.dll` / `steamclient64.dll` under Wine"
tags: launch, wine, x86, shared-prefix
created: 2026-12-16
updated: 2026-12-16
---

# Snakebird (x86) title menu unverified under Wine 11.23

Raised 2026-12-16 on Fedora by the user, after this session called Snakebird's failure an unstable
x86 WGL path without tracing it. That label was wrong.

Observed, wine-staging 11.23, headless Gamescope, `wine_run 357300 --no-cloud-upload --keep local`:

- run `20261216-111848`, `--seconds 70`: fumarole's steamclient loads, signs in, serves
  `SteamClient017`, and `Snakebird.exe` opens its swapchain through Wine WGL. Then Gamescope exits
  -9 with no frame.
- run `20261216-112129`, `--seconds 45`: the frame is black.

Cause of both: another session was running Devil May Cry 5 through `wine_run` in the same shared
prefix at the same time.

- The -9: DMC5 run `20261216-111910` started at 11:19:10. Its Gamescope (pid 1740999) aborted at
  11:19:35 in `handle_wl_surface_id` (coredump, gamescope 3.16.31), and its cleanup SIGKILLed every
  process carrying the prefix's `WINEPREFIX`. That included this run's Gamescope, because `wine_run`
  hands Gamescope the launch environment. See `stop-ends-whole-prefix.md`.
- The black frame: DMC5 run `20261216-112127` started 2 s before it, in the same prefix and on the
  same GPU, compiling about 10k pipelines. The two launchers also overwrote each other's
  `ActiveProcess` key (`activeprocess-shared-between-games.md`). The frame says nothing about
  Snakebird.

## Resolution

No Snakebird defect: both failures came from the other run in the shared prefix. With the prefix to
itself (run `20261216-114451`, wine-staging 11.23, `wine_run 357300 --seconds 70 --no-cloud-upload
--keep local`) Snakebird reaches its title menu (Start, Settings, Credits, Quit game). The shared
prefix itself is worked in `docs/plans/concurrent-games-one-prefix.md`.
