---
id: 19
title: Steam Workshop items for a game
status: planned
created: 2026-12-23
---

# Steam Workshop items for a game

Asked by the user 2026-12-23: games run through fumarole should have Workshop support.

What it has to do:

1. List the items the account is subscribed to for an app, and subscribe and unsubscribe.
2. Download them, keep them up to date before a launch and remove what is no longer subscribed, with the depot code
   that installs games (`content/`); items kept as a single uploaded file as well as depot items.
3. Tell the running game: `ISteamUGC` and the older `ISteamRemoteStorage` published-file calls answer which items are
   subscribed, their state, folder and details, so a game's own mod list works.
4. Browsing: search an app's Workshop and read an item, for openSU's page (openSU plan 438).

To find out first: what the service calls return for a real subscribed item, and which calls real games make at start.
It adds no logon of its own: the work goes on the session a listing or a launch already has (issue 17).

Proof: an owned game with a subscribed item downloads it and shows it in its own mod list.
