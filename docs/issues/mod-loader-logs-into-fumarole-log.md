# A Lucent-based mod loader in the game logs into fumarole's log

Status: fixed 2026-12-16. Cause: `launch/wine_launch.cpp` and `launch/native_launch.cpp` gave the
game's process `LUCENT_LOG_FILE` for fumarole's steamclient, and any other Lucent user loaded there
reads the same variable. fumarole's Lucent now reads its own names, `FUMAROLE_LOG_FILE` and
`FUMAROLE_DEBUG` (CMake's `LUCENT_LOG_FILE_ENV` and `LUCENT_CHANNEL_ENV`), and the launchers set
`FUMAROLE_LOG_FILE`. Fedora: `launch 236090 --json` lists `FUMAROLE_LOG_FILE` and no
`LUCENT_LOG_FILE`; a `wine_run 236090` still logged the steamclient's interfaces into its
`fumarole.log`.

Reported 2026-12-16 by the `fedora` session: the re-mod-loader (a Lucent-based proxy
`mfreadwrite.dll`) inside Devil May Cry 5 wrote into fumarole's log instead of its own file.
