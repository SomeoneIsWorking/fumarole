# Zuma's Revenge does not offer or keep Hi-Res when fumarole starts it

Status: open.

Asked for 2026-12-24 (openSU, Fedora; for the tablet): Zuma's Revenge (3620) has to offer Hi-Res and keep it when
`fumarole launch` starts it, on Android too. So far only wine-android's test tool sets the game up for it, by app.

Expected: any game on PopCap's Steam wrapper is set up from its own files before it first reads its settings, and
Hi-Res turned on in the options is still on after a second start.

## Cause

- The wrapper runs the game as `popcapgame1.exe`, which reads `HiRes` from `Software\PopCap\ZumasRevenge` before
  `partner.xml` moves its settings to `Software\SteamPopCap\ZumasRevenge`. The options write the second key, so the
  next start does not see the choice.
- `compat.cfg` `GetAppDefaultRes` offers Hi-Res only on an NVIDIA or ATI card and a screen at least 1000 high. A tablet's
  GPU is neither, and a scaled desktop reports a smaller screen to a program that is not DPI-aware.

## Fix

`fumarole-launch` sets all three in the prefix before it starts the game (`src/launcher/popcap_prefix.*`,
`docs/launch.md`). `popcap_prefix_check.exe` passes 10 of 10 in new prefixes, x86 on an ATI card (no GPU reported) and
x64 on a software one (`1002:73df` reported).

## Left

- The game itself, started twice, on Fedora and on the tablet.
