---
id: 15
title: Risk of Rain 2 stops at "Failed to start Steamworks Integration"
status: resolved
symptom: the game's first screen is a "Startup Failure" dialog offering only "Quit to Desktop"
state_items: ""
tags: steamclient, facepunch, unity
created: 2026-12-16
updated: 2026-12-23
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

Cause: `steamclient/apps_methods.cpp` answered null for `GetAppInstallDir` and
`GetAvailableGameLanguages`, both of which Facepunch.Steamworks reads as it starts. Which of the two
stopped it was not separated; both are served since 3692c49, with `GetAppBuildId`.

Shown 2026-12-23 on Fedora in system Wine, in a new prefix: the log has the install directory and the
eleven languages, the game reads its 205 achievements, and its main scene comes up asking for a
profile name instead of the dialog. `SetRichPresence`, `RequestFriendRichPresence` and
`GetFavoriteGameCount` are still not served and do not stop it.
