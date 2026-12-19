# Linux builds made for the Steam Runtime miss its libraries

Status: open.

Found 2026-12-19 on Fedora: `wine_run 391540` (Undertale's Linux build, 32-bit GameMaker
`runner`) exits with SIGSEGV about 0.8 s after steam-host starts it, before it loads the
steamclient. `ldd runner` lists `libcrypto.so.1.0.0`, `libssl.so.1.0.0` and `libGLU.so.1` as not
found: Steam starts such a game inside the Steam Linux Runtime (scout, app 1070560, on the soldier
container), which carries those, and Fedora has none of them. Putting scout's i386 library folders
on `LD_LIBRARY_PATH` by hand still crashes, so the libraries alone outside its container are not
enough. Baba Is You (64-bit, its own libraries in `bin64`) needs no runtime and runs.

fumarole's 32-bit `steamclient.so` itself works through Undertale's own `libsteam_api.so` (SDK
1.3x, which checks `steam.pid`): a test program run with the private home's `.steam` gets
`SteamAPI_Init` 1, `signed in`, `BIsSubscribedApp(391540) -> true` and the account's steam id
through `GetSteamID` (a class returned through the hidden pointer on i386).

Proper fix: `launch` runs a native game through the Steam Linux Runtime the way Steam does:
fumarole installs the runtime apps (1070560 scout, 1391110 soldier, 1628350 sniper) like any app,
picks the one Steam picks for the game, and starts the game through the runtime's entry point
inside steam-host, with the private home and fumarole's `.steam` visible in the container.
