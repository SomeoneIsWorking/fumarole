---
id: 45
title: A game with many small cloud saves takes long to start
status: resolved
symptom: Slay the Spire's first start waits a long time on its saves
state_items: "Steam Cloud sync (`fumarole cloud`, at launch and after exit, `ISteamRemoteStorage` from the local store)"
tags: cloud, launch
created: 2026-12-29
updated: 2026-12-29
---

# A game with many small cloud saves takes long to start

Reported 2026-12-29 on the Mac. `cloud_sync.cpp:CloudSync::sync` fetched one file after another, and
a small file is nearly all waiting on the server. Eight now come at a time into `cloud-incoming`, one
per SHA-1, and the saves change only once all have arrived (`docs/cloud.md`).

2026-12-30: the Android build had stopped compiling since, as the NDK's libc++ has no `std::jthread`; the eight are `std::async` now.
