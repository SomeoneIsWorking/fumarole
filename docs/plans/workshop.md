---
id: 19
title: Steam Workshop items for a game
status: in-progress
created: 2026-12-23
updated: 2026-12-23
---

# Steam Workshop items for a game

Asked by the user 2026-12-23: games run through fumarole should have Workshop support. openSU's page is its plan 438,
built on the CLI contract in [workshop.md](../workshop.md).

Built: subscriptions, search and details with preview pictures, downloads, updates and removals (`fumarole workshop`),
one sign-in for a page that stays open (`workshop session`), and `ISteamUGC` and `ISteamRemoteStorage`'s published-file
calls in the running game. A launch adds no sign-in of its own (issue 17): it records the subscriptions on the one it
has, and does not download, as an item can be gigabytes and a launch shows no progress.

Learned:

- `PublishedFile.GetUserFiles` answers EResult 2 without the account's Steam id; with it and no app id it lists the
  subscriptions of every app.
- Items come in two kinds in one app: a manifest in the app's Workshop depot, or one uploaded file with a web address.
- `cdn.steamusercontent.com` breaks off about one TLS handshake in twenty, to any client, so an uploaded file is asked
  for up to four times.
- Overloaded methods sit in another order in Linux and macOS libraries
  ([issue 20](../issues/overloads-swapped-in-native-games.md)).

Shown on Fedora against Steam 2026-12-23: the commands, both kinds of item, and the interfaces' answers to a test client
(`tools/fumarole_tools/workshop_probe.py`) on a game's own `libsteam_api.so`.

A session answers while items download and can stop them, so a page and its downloads need one sign-in. Shown without
Steam: commands answered in order, `installed`, `stop`, which answers for every sync it drops, and the end of input; still to show with a real download.

Hello Neighbor on 2026-12-23 (hidden run) started with its 2 items recorded and nothing to download, and was ended on a
black screen after its splash, before it asked for them.

Still to show: a game listing a subscribed item in its own mod list (Hello Neighbor has two), and `UGCDownload` with
`UGCRead`, whose one try met a broken handshake before the repeated asking was added.
