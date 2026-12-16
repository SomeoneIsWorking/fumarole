---
id: 15
title: Risk of Rain 2 stops at "Failed to start Steamworks Integration"
status: open
symptom: the game's first screen is a "Startup Failure" dialog offering only "Quit to Desktop"
state_items: ""
tags: steamclient, facepunch, unity
created: 2026-12-16
updated: 2026-12-16
---

# Risk of Rain 2 stops at "Failed to start Steamworks Integration"

Seen 2026-12-16 on Fedora, run `20261216-204637`: Risk of Rain 2 (632360) under `wine_run`, in a
scratch prefix. fumarole's steamclient signs in and serves the game's interfaces. Then the game
shows "Startup Failure: Failed to start Steamworks Integration".

The slots it asks for that are not served:
- `ISteamApps::GetAppInstallDir`, `GetAppBuildId` and `GetAvailableGameLanguages`
  (`STEAMAPPS_INTERFACE_VERSION008`);
- `ISteamFriends::SetRichPresence` (`SteamFriends015`);
- `ISteamMatchmaking::GetFavoriteGameCount` (`SteamMatchMaking009`).

Facepunch.Steamworks reads the install directory and build id at startup, so a null
`GetAppInstallDir` is the first suspect. Not traced yet.
