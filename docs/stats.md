# User stats and achievements (`src/stats/`)

Owns the signed-in account's stats and achievements for one app: the schema and the values Steam
holds, local changes, and storing them back to the account.

- Read: `ClientGetUserStats` (EMsg 818; `game_id`, `steam_id_for_user`, `schema_local_version` -1,
  `crc_stats` 0) is answered on its job by `ClientGetUserStatsResponse` (819): `schema` (binary
  KeyValues), `crc_stats`, `stats` (`stat_id`, raw 32-bit `stat_value`) and `achievement_blocks`
  (`achievement_id` = the block's stat id, one `unlock_time` per bit).
- Schema: `<appid>/stats/<id>` with `type` (1 int, 2 float, 3 average rate, 4 achievements, 5 group
  achievements; older schemas spell the name), `name`, `min`, `max`, `incrementonly`, `default`.
  An achievements stat's `bits/<n>` are its achievements: `name`, and `display/name`,
  `display/desc` (a value or a block of languages, English taken) and `display/hidden`. An
  achievement is unlocked when bit `n` of its block's value is set.
- Values: an int stat's value is an int32; a float or average-rate stat's value is the float's
  bits. A set is refused for an unknown name, a type mismatch, a value outside `min`/`max`, or a
  decrease of an `incrementonly` stat. A changed stat (an achievement sets its block's bit) is
  marked dirty.
- Store: `ClientStoreUserStats2` (5466; `game_id`, settor and settee the account, the last
  `crc_stats`, `explicit_reset` false, the dirty stats) is answered by
  `ClientStoreUserStatsResponse` (821): `eresult`, the new `crc_stats`, and
  `stats_failed_validation` whose `reverted_stat_value` replaces the local value. With nothing
  dirty nothing is sent. Achievements whose bit Steam now holds and did not before are reported as
  newly unlocked.
- On disk (`stats_files.*`): after a load and after each store, `<data>/stats` holds what Steam holds, in
  the names and layout of the Steam client's `appcache/stats`: `UserGameStatsSchema_<app>.bin`, the
  schema as sent, and `UserGameStats_<account>_<app>.bin` with `cache/<id>/data` and
  `cache/<id>/AchievementTimes/<bit>`. openSU reads a game's achievements from them (its plan 99).
- Clearing an achievement, resetting stats and average-rate updates are not implemented.

## Leaderboards (`leaderboards.*`)

The running app's leaderboards on Steam's leaderboard service. Every message carries the app in
the proto header's `routing_appid` (`cm::Client::call_for_app`); without it Steam answers
EResult 8 (InvalidParam).

- Find: `ClientLBSFindOrCreateLB` (5416; `app_id`, sort method, display type,
  `create_if_not_found`, name) answered by 5417: `eresult`, `leaderboard_id` (the game's
  `SteamLeaderboard_t`), entry count, sort method, display type, name. A found board is kept for
  the name, count, sort and display accessors.
- Entries: `ClientLBSGetLBEntries` (5418; board, ELeaderboardDataRequest, range, user ids for the
  "users" request) answered by 5419: entry count and entries (user, global rank, score, details as
  little-endian int32s, UGC). Each download is kept under its own handle
  (`SteamLeaderboardEntries_t`) for `GetDownloadedLeaderboardEntry`.
- Score: `ClientLBSSetScore` (5414; board, score, details, upload method) answered by 5415:
  `score_changed`, new and previous global rank. UGC: `ClientLBSSetUGC` (5529/5530).

The Windows steamclient (`docs/steamclient.md`) loads the running app's stats on the session's
worker after sign-in and serves `ISteamUserStats` from them.

## Check it

`fumarole stats <appid>` prints each achievement (`unlocked`/`locked`, display name) and each
number stat as Steam holds them, read-only; the log line is
`[stats] app <id>: schema of N stats and M achievements, K unlocked`. Vampire Survivors (1794680)
reads 11 stats and 243 achievements; Bloons TD 6 (960090) 50 stats, 156 achievements, 127
unlocked; Upload Labs (3606890) 43 achievements, 33 unlocked.

Leaderboards: Devil May Cry 5 (601150) under `wine_run` logs
`FindLeaderboard(Estimation0772) -> EResult 1 from Steam, id 3097471, ... entries` and
`DownloadLeaderboardEntries(3097471, request 0, 1..100, 0 users) -> EResult 1 from Steam, 100
entries, 100 names asked`.
