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

Each `account::Session` is one logon. One game started from a running openSU makes 2:

| Logon | Made by |
| --- | --- |
| App info, licences, launch intent, cloud sync before and after, exit signal | `cli/launch_session.*`, held by `cli/launch_command.cpp:launch_app` |
| The game's own | `steamclient/connection.cpp:Connection::Connection`, at the first `CreateInterface` |

The game's is one per process that loads the steamclient: a game whose launcher and game both do
makes 3. A launch that lost its connection during the game makes one more. A launch that installs Valve's steamclient for a SteamStub game does so in the first session.

openSU's calls (its `src/`):

| Call | Caller | Logons |
| --- | --- | --- |
| `library --json` | `library/steam.cpp:Provider::askLibrary`, at start and the player's refresh; `list` and `updates` before plan 18's step 2 | 1, was 2 |
| `updates --json` | `library/steam.cpp:Provider::markUpdates`, for a changed install and every 30 min of listing | 1 |
| `launch` | `launch/handoff.cpp:Handoff::beginScope` | 2, was 3 |
| `install` (updates too) | `app/fumarole_install_job.cpp` | 1 |
| `web-session` | `app/steamgriddb_account.cpp`, on Connect SteamGridDB | 1 |
| `auth --qr`, `--from-steam`, `--import` | `app/fumarole_sign_in.cpp` | 1 |
| `prefix start`/`stop`, `installed`, `auth --status`, `auth --export`, `uninstall` | `library/wine.cpp`, `library/fumarole_installs.cpp`, `app/uninstall_job.cpp` | 0 |

A hidden test run starts openSU and one game: 2 + 3 = 5 logons then, so 113 is about 22 runs; 1 + 2 = 3 now. openSU
runs no `cloud` or `launch --json` of its own.

While Steam refused, openSU asked again every 2 minutes and at every other listing, with `list` and then
`updates`: about 60 refused logons an hour from an openSU at rest.

## Done

- `account/stored_sign_in.*` says what Steam's answer means for the stored sign-in, which Steam accepted
  once or it would not be stored. EResult 5 is "Steam is refusing sign-ins for now. Try again later.",
  exit status 75. For a sign-in that is not stored yet it stays "logon refused with EResult 5".
- The wait is no dead end. The time of the first refusal is kept beside the account (`refused-since`)
  and removed by an accepted logon or a new sign-in. After 24 hours the words are "Steam has refused this
  sign-in since <time>. Sign in to Steam again.", exit status 77. The 24 hours is a choice, not something
  measured: the one refusal seen lasted 20 to 100 minutes.
- A refresh token whose own `exp` has passed (`account/refresh_token.*`) is "sign in again", exit 77,
  before any connection.
- None of these changes the stored sign-in; it stays until a new one is accepted.
- openSU shows those words for a launch, an install, a listing and Connect SteamGridDB, keeps the
  games listed, offers the new sign-in on 77, and asks again after 30 minutes or at the player's
  refresh (openSU issue 431).
- `library --json` answers `list` and `updates` in one logon, and openSU's start uses it
  ([plan 18](../plans/fewer-logons-per-launch.md), step 2). `updates` with nothing installed logs on no
  more.
- A launch keeps its session until the exit sync (plan 18, step 1).

## Left

- The refusals and `library` seen in the product: only made-up tokens and stand-ins have shown them.
- How Steam answers a revoked sign-in is not known. With EResult 5 the player is told to wait for the
  first 24 hours.

Until then test runs that log on are few and spaced (openSU `docs/plans/hidden-game-runs.md`).
