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

## The logons, counted from the code

Each `account::Session` is one logon. One game started from a running openSU makes 3:

| Logon | Made by |
| --- | --- |
| Prepare: app info, licences, launch intent, cloud sync before | `cli/launch_command.cpp:launch_app` |
| The game's own | `steamclient/connection.cpp:Connection::Connection`, at the first `CreateInterface` |
| Cloud sync after and the exit signal | `cli/cloud_command.cpp:cloud_files`, called by `launch_app` |

The game's is one per process that loads the steamclient: a game whose launcher and game both do
makes 4. A launch that installs Valve's steamclient for a SteamStub game does so in the first session.

openSU's calls (its `src/`):

| Call | Caller | Logons |
| --- | --- | --- |
| `list --json` | `library/steam.cpp:Provider::listOwned`, at start and the player's refresh | 1 |
| `updates --json` | `library/steam.cpp:Provider::markUpdates`, at start, refresh, a changed install and every 30 min of listing | 1 |
| `launch` | `launch/handoff.cpp:Handoff::beginScope` | 3 |
| `install` (updates too) | `app/fumarole_install_job.cpp` | 1 |
| `web-session` | `app/steamgriddb_account.cpp`, on Connect SteamGridDB | 1 |
| `auth --qr`, `--from-steam`, `--import` | `app/fumarole_sign_in.cpp` | 1 |
| `prefix start`/`stop`, `installed`, `auth --status`, `auth --export`, `uninstall` | `library/wine.cpp`, `library/fumarole_installs.cpp`, `app/uninstall_job.cpp` | 0 |

A hidden test run starts openSU and one game: 2 + 3 = 5 logons, so 113 is about 22 runs. openSU
runs no `cloud` or `launch --json` of its own.

While Steam refused, openSU asked again every 2 minutes and at every other listing, with `list` and then
`updates`: about 60 refused logons an hour from an openSU at rest.

## Done

- `account/logon_refusal.*:check_logon` tells the two refusals apart. Only a sign-in Steam accepted is
  ever stored, so EResult 5 for the stored one is `SignInsRefused`: "Steam is refusing sign-ins for
  now. Try again later.", exit status 75. The stored sign-in is not touched. For a new one it stays
  "logon refused with EResult 5".
- openSU shows those words for a launch, an install, a listing and Connect SteamGridDB, keeps the
  games listed, and asks again after 30 minutes or at the player's refresh (openSU issue 431).
- `updates` with nothing installed logs on no more.

A launch still makes 3 logons: none can go without sharing a session across the game's run, which is
[plan 18](../plans/fewer-logons-per-launch.md) and waits for a decision.

## Left

- Plan 18.
- The refusal seen in the product: only made-up accounts and stand-ins have shown it. How Steam
  answers a stored sign-in that ran out or was revoked is not known; if that is EResult 5 as well, the
  player is told to wait when a new sign-in is what helps.

Until then test runs that log on are few and spaced (openSU `docs/plans/hidden-game-runs.md`).
