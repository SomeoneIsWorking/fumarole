---
id: 17
title: Steam refuses the account's logons after many in a short time
status: open
created: 2026-12-23
---

# Steam refuses the account's logons after many in a short time

Seen 2026-12-23 on Fedora: about 113 logons in half an hour, from openSU's hidden test runs of two
games, and Steam then refused every logon of the account with EResult 5, first at about 01:50 UTC and
still at 02:10. While it lasts no game starts through fumarole and openSU's list of the account's
games fails. The one try at 03:30, with the same stored sign-in, was accepted and listed the
library: the refusal is a limit that lifts, not a revoked sign-in. How long it lasts is between
20 and 100 minutes.

EResult 5 reads as a wrong password, so a player could be told to sign in again when waiting is what
helps.

Each launch logs on several times: to prepare it, in the game's steamclient, and again to sync
the cloud after it. Every `list` and `cloud` call logs on by itself too.

To do:
- Count the logons of one launch from openSU and drop those that can share a session.
- Tell a refusal of a sign-in accepted shortly before from one never accepted, and say to wait.

Until then test runs that log on are few and spaced (openSU `docs/plans/hidden-game-runs.md`).
