# Devil May Cry 5 boots to "A network error has occurred"

Status: fixed 2026-12-16.

Reported 2026-12-16 (Fedora, through the fedora session): Devil May Cry 5 (601150) under fumarole
shows its "A network error has occurred" popup at boot before the title screen. The machine has
internet, so the earlier note that Capcom's RE_NET backend is unreachable headless and optional is
unproven. Wanted: the title screen with no popup. Suspected cause: a steamclient call RE_NET uses for
Capcom sign-in (auth or web API ticket, encrypted app ticket, leaderboard, friend count, or a call
result it waits on) is unserved or answered wrongly.

## Cause

`src/steamclient` did not serve `ISteamUserStats::FindLeaderboard`: its stub answered
`k_uAPICallInvalid` (0) when DMC5 looked up its `Estimation0772` leaderboard about 30 s after start,
and DMC5 shows "A network error has occurred" when that call fails (answering it removes the popup). No auth or
encrypted ticket call is made before the popup; the only other gap, `GetFriendCount` = 0, is not
it. Capcom's RE_NET backend was never involved.

## Fix

Leaderboards are served from Steam (`src/stats/leaderboards.*`, `steamclient/leaderboard_methods.cpp`,
`docs/stats.md`). Two findings on the way: Steam's leaderboard service answers EResult 8 unless
the proto header carries `routing_appid` (`cm::Client::call_for_app`), and once the board
downloads, DMC5 calls `GetFriendPersonaName` for each entry, whose unserved null return crashed
it (page fault reading 0). Persona names now come from Steam (`src/account/personas.*`), asked for
every downloaded entry as Steam's client does.

## Proof

`wine_run 601150 --seconds 60 --no-cloud-upload --keep local --dll-overrides
'd3d12=n;d3d12core=n;dxgi=n;d3d11=n;d3d10core=n;dinput8=b'`, no keys pressed: the log shows
`FindLeaderboard(Estimation0772) -> EResult 1 from Steam, id 3097471, 25182 entries` and the
100-entry download with 100 names asked; the frame is the Devil May Cry 5 title with no popup. At
105 s the game has moved on to its attract intro, still with no popup. Before the fix the same run
showed the popup at 130 s. Frames and both logs are kept under the gitignored
`env-assets/proof/dmc5-network-error/` on the Fedora machine.
