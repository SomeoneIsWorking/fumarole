---
id: 11
title: Installed games asked for interface versions the steamclient did not serve
status: resolved
symptom: a game's steam_api asks for a version fumarole does not serve, logs "unknown interface version", and fails without a message (Escape Goat had no window)
state_items: "Interface versions the installed games ask for"
tags: steamclient, interfaces
created: 2026-12-16
updated: 2026-12-24
---

# Installed games asked for interface versions the steamclient did not serve

Raised 2026-12-16 by openSU's coordinator after Escape Goat
([escape-goat-no-window-umu](escape-goat-no-window-umu.md)): find these statically for every
installed Steam game on Fedora, serve the missing versions with checked slots, and keep the scan
rerunnable.

`tools/fumarole_tools/interface_scan.py` found 17 installed Windows games with gaps on Fedora,
fumarole's installs and the desktop Steam client's, before the change:

- Zuma's Revenge: `SteamClient008` and its set (`SteamUser012`, `SteamFriends005`,
  `SteamUtils004`, `STEAMAPPS_INTERFACE_VERSION003`, `STEAMREMOTESTORAGE_INTERFACE_VERSION002`,
  `STEAMUSERSTATS_INTERFACE_VERSION006`, `SteamMatchMaking007`, `SteamMatchMakingServers001`,
  `SteamNetworking003`, `SteamGameServer009`, `SteamMasterServerUpdater001`).
- Guacamelee!: `SteamClient015`, `SteamFriends014`, `STEAMAPPS_INTERFACE_VERSION006`,
  `STEAMUGC_INTERFACE_VERSION002`. Gatling Gears: `SteamFriends014`,
  `STEAMAPPS_INTERFACE_VERSION006`, `STEAMUGC_INTERFACE_VERSION001`. Borderlands 2:
  `STEAMHTTP_INTERFACE_VERSION001`, `STEAMREMOTESTORAGE_INTERFACE_VERSION008`,
  `STEAMSCREENSHOTS_INTERFACE_VERSION001`.
- Risk of Rain 2, Spyro Reignited Trilogy, Crash Bandicoot N. Sane Trilogy, Celeste:
  `SteamController006`, `STEAMINVENTORY_INTERFACE_V002`, `STEAMHTMLSURFACE_INTERFACE_VERSION_004`.
- Darksiders Genesis `STEAMUGC_INTERFACE_VERSION009`, Cuphead `STEAMUGC_INTERFACE_VERSION007`,
  God of War `STEAMUGC_INTERFACE_VERSION015`, `SteamNetworkingSockets011`, `SteamInput005`, Hades
  `SteamInput005`.
- The Witcher 3: `SteamClient023`, `SteamUtils011`, `SteamInput007`, `SteamNetworkingSockets013`,
  `SteamMatchMakingServers003`, `STEAMAPPS_INTERFACE_VERSION009`,
  `STEAMREMOTEPLAY_INTERFACE_VERSION004`.
- Hollow Knight, The Big Catch: Tacklebox: `STEAMTIMELINE_INTERFACE_V001`.

Fixed: every version with a flat-API dll among the installs comes from `flat_api.py`, with nine
more games' dlls as inputs (a game file can now lend the dll its version strings); the 2010-2013
versions are in `legacy_sdk_specs.h`, generated since 2026-12-16 from Valve's own
`steamclient.dll` ([legacy-specs-from-unlicensed-headers](legacy-specs-from-unlicensed-headers.md),
`docs/steamclient.md`). The scan reports `0 games with gaps`, and `steamclient_vtable_check.exe`
builds every served version on x86 and x64.

Left out by the scan's rule, not served: `SteamGameCoordinator001` and wrapper constants for
families the game's own steam_api cannot reach (no flat export or accessor).

Proof (Fedora, wine-staging 11.23, scratch prefix): Zuma's Revenge (3620), `wine_run 3620
--seconds 60`, run `20261216-132625`. The log lists `SteamClient008` through
`STEAMREMOTESTORAGE_INTERFACE_VERSION002` with no `unknown interface version`, and the frame is
its title screen with "Click to continue". Before the change, its first request for
`SteamClient008` was answered with nothing; whether the game drew a frame without Steam was not
run.

2026-12-23: I Am Fish (1472560), installed after the scan, had seven gaps and stayed at its title:
`SteamUser020`, `STEAMUGC_INTERFACE_VERSION014`, `SteamController007`, `SteamInput001`,
`SteamGameServer013`, `SteamNetworkingSockets008`, `SteamNetworkingUtils003`. All seven are in
`legacy_sdk_specs.h` now, from the same adapter tables, and the game reaches its main menu. A game
installed later can still ask for an unserved version, so the scan is run again after an install.

2026-12-24: Binary Domain (203750) logged `unknown interface version SteamFriends011` and also carries
`STEAMUSERSTATS_INTERFACE_VERSION010`. Both come from the same adapter tables: 63 and 41 slots, none
without its words. `SteamFriends011` slot 24 (`ActivateGameOverlayToStore` with one argument, which Valve
reshapes) and slot 35 are stubs. `steamclient_vtable_check.exe` builds all 142 versions on x86 and x64.
