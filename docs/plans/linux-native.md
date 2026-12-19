# Linux builds of games, natively

Status: built 2026-12-19. Baba Is You reaches its title on Fedora (`docs/project-state.md`); games
made for the Steam Runtime wait on it ([issue](../issues/linux-builds-need-steam-runtime.md)).

Asked 2026-12-19 on the Ally, through openSU's coordinator: fumarole runs only Windows builds on
Linux, so a Steam game whose installed build is Linux (bit Dungeon II, Shovel Knight 250760,
Undertale 391540, Graveyard Keeper 599140, BIT.TRIP Runner2 218060 on the Ally, which has no
Steam client) does not start. fumarole should run those builds without Valve's client, as it runs
a macOS build on macOS.

1. A Linux `steamclient.so` from the same sources as the dylib, x86_64 and i386, exporting only
   `CreateInterface` and the `Steam*` entry points, with the C++ runtime inside.
2. `fumarole launch` on a `linux` install: what a Linux `libsteam_api.so` looks for under
   `~/.steam` given to the game without touching a real Steam install's files.
3. `installed --json` and `launch --json` tell a consumer (openSU) which builds launch here.

Proof: one Linux-native Steam game owned by the account reaches its title screen in headless
Gamescope on Fedora, its log showing `signed in` and the ownership answer.
