---
id: 19
title: Steam Workshop items for a game
status: in-progress
created: 2026-12-23
updated: 2026-12-25
---

# Steam Workshop items for a game

Asked by the user 2026-12-23: games run through fumarole should have Workshop support. openSU's page is its plan 438,
built on the CLI contract in [workshop.md](../workshop.md).

Built: subscriptions, search and details with preview pictures, downloads, updates and removals (`fumarole workshop`),
one sign-in for a page that stays open (`workshop session`), and `ISteamUGC` and `ISteamRemoteStorage`'s published-file
calls in the running game. A launch adds no sign-in of its own (issue 17): it records the subscriptions on the one it
has, and does not download, as an item can be gigabytes and a launch shows no progress.

Learned:

- Hello Neighbor (521890) replaces the `Mods` copy of each subscribed item with the item's folder at every start (seen
  2026-12-23): an item subscribed but not downloaded loses a copy put there by hand, so items are synced before a
  start. The `Mods` folder of an item that is no longer subscribed is the game's and stays, but is not loaded.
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
Steam: commands answered in order, `installed`, `stop`, which answers for every sync it drops, and the end of input. Shown
with real downloads of 221 and 596 MB on 2026-12-23, driven by openSU's page: Browse's next page came while the first item
downloaded, a stop ended the second, and both were unsubscribed from again.

Hello Neighbor asked for its 2 items itself on 2026-12-23 (hidden run `20261223-123803`): `SendQueryUGCRequest` gave it both
from Steam, `GetItemState` said installed and `GetItemInstallInfo` gave each one's folder. The run had no sound device and
stood still at the publisher's logo, before its menu.

Still to show: the items on screen in a game's own mod list (Hello Neighbor's Modding), and `UGCDownload` with
`UGCRead`, whose one try met a broken handshake before the repeated asking was added. It needs a subscribed item
that is one uploaded file; the account's one item of Hello Neighbor is a depot's (2026-12-25).

Two hidden runs of Hello Neighbor on 2026-12-25 (Return, then a virtual pad's A) stayed at "press to continue": the
title took neither, so its Modding list has to be opened by hand.
