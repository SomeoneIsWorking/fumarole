---
id: 20
title: A Linux or macOS game's overloaded Steamworks calls reached the wrong overload
status: resolved
symptom: GetStat and SetStat take an integer for a float and the other way round, in native builds only
state_items: "Linux builds of games, natively; macOS builds of games, natively"
tags: steamclient, interfaces, native
created: 2026-12-23
updated: 2026-12-23
---

# A Linux or macOS game's overloaded Steamworks calls reached the wrong overload

Found 2026-12-23 on Fedora with `STEAMUGC_INTERFACE_VERSION018`, comparing the slots Baba Is You's
Linux `libsteam_api.so` calls with the tables.

The slot tables come from Windows libraries. MSVC puts a class's overloads of one name together, the
last declared first; the Itanium ABI of Linux and macOS keeps the order they are declared in. So
`GetStat`, `SetStat`, the user and global stats, `GetAchievementProgressLimits`,
`CreateQueryAllUGCRequest` (page and cursor) and `GetQueryUGCKeyValueTag` were each other's in a
native build. An integer stat was answered as a float. `ISteamInventory::SetProperty` and
`SteamNetworkingUtils` have such overloads too and are not served.

`vtable.cpp:restore_declared_order` now puts those pairs back in the declared order outside Windows.
Every other served interface of that library has its methods where the tables say.
