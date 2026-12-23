---
id: 28
title: A game that runs its own server loses Steam as it starts
status: resolved
symptom: the log says CreateLocalUser was not served, then "signed out", and later BIsSubscribed is false
state_items: ""
tags: steamclient, game-server, unreal
created: 2026-12-23
updated: 2026-12-23
---

# A game that runs its own server loses Steam as it starts

Seen 2026-12-23 on Fedora with Hello Neighbor (521890, Unreal): `CreateLocalUser` was answered 0, half
a second later the game shut Steam down, and `BIsSubscribed` then answered false with 0 licences.

Cause: `steamclient/client_methods.cpp` had no `CreateLocalUser`, so the game's server did not start and
the game gave up Steam with it. `connection.cpp:Connection::owns` forgot the licences at the shutdown.

Now the game gets a server user with its own callbacks and an offline ISteamGameServer
(`docs/steamclient.md`), and ownership is still answered after a shutdown.

Shown on Fedora in system Wine: `game server user on pipe 3`, `InitGameServer: app 521890`, no
`signed out`, the stats loaded, and the title ("Press Enter to continue") within seven and a half
minutes on a busy machine.

The black screen first reported with this is not shown to come from it: the game is also black for more
than a minute without Steam. No game has been seen logging its server on, nor asking about ownership
after a shutdown since the change.
