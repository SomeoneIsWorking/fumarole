---
id: 43
title: Games on older Steamworks versions crash after saving
status: resolved
symptom: Resident Evil 5 closes without a word when a saved game is continued, right after it saves
state_items: "Steam Cloud sync (`fumarole cloud`, at launch and after exit, `ISteamRemoteStorage` from the local store); Leaderboards (`ISteamUserStats` find, entries, score, UGC)"
tags: steamclient, interfaces, cloud
created: 2026-12-29
updated: 2026-12-29
---

# Games on older Steamworks versions crash after saving

Reported 2026-12-29 on the Mac: Resident Evil 5 (21690) exits by itself on entering the game.

`ISteamRemoteStorage::GetQuota` fills two int32 up to `STEAMREMOTESTORAGE_INTERFACE_VERSION013` and
two uint64 from 014. `remote_storage_methods.cpp:quota` wrote two uint64 for every version, so the
game's save step (version 012) had its return address overwritten with zero and returned to 0.

Each version now gets counts of its own width. `GetDownloadedLeaderboardEntry` had the same fault:
`LeaderboardEntry_t` has no UGC handle before `STEAMUSERSTATS_INTERFACE_VERSION008`. A comparison of
all served methods' pointer types across the versions Proton's `lsteamclient` lists shows no other.

`steamclient_out_size_check` calls `GetQuota` on all 16 versions and fails on a write past the room
a game has: 13 failed before, 0 after. The saved game, continued hidden on the Mac, reaches the
level and runs on.
