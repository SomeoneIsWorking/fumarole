# The game crashes when the steamclient cannot reach Steam over TLS

Seen 2026-11-25 on the Huawei MatePad (wine-android, Wine 11.22 + FEX), before its Wine had GnuTLS:
Snakebird (357300, x86) through `fumarole-launch.exe` loads `steamclient.dll`, serves every
`SteamClient017` interface, and then the game dies with `c0000005` (exit `-1073741819`). The Wine log
shows `secur32: no schannel support`, two `EXCEPTION_WINE_CXX_EXCEPTION` and an unhandled access
violation at `0x7b092e59` on a thread of the game, and the steamclient log has no `[cm]` line.

Expected: a failed connection posts `SteamServerConnectFailure_t` (102) and the game keeps running
offline, as `docs/steamclient.md` describes. The `Connection` worker's exception from curl's
Schannel failure escapes the thread instead.

Reproduce: run a Wine whose `secur32` has no Schannel (no GnuTLS) and start any game through
`fumarole-launch.exe`. With GnuTLS in that Wine the same run signs in and the game reaches its menu.
