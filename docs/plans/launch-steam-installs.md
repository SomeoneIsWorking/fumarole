# Launching games Steam installed

Status: built for Windows builds; Steam's native Linux builds are refused (no Linux steamclient).

Asked by the player (2026-12-01, Fedora), after openSU could not run Snakebird hidden because Steam
had installed it:

> And it shouldn't matter if a game is installed via steam or fumarole, fumarole should be able to
> use games installed via Steam

`fumarole launch <appid>` runs a game Steam installed as it runs its own: found through Steam's
libraries (`libraryfolders.vdf`, `steamapps/appmanifest_<appid>.acf`, `common/<installdir>`), with
fumarole's steamclient and the player's Wine, Steam not running. A launch only reads Steam's files;
installing, updating and moving in Steam's library is [plan 31](share-steams-library.md).

Built: `content/steam_installs.*`. Shown with The Big Catch: Tacklebox (2985610), which Steam
installed here as its Windows build on another drive: `fumarole launch 2985610 --json` resolves
Steam's install and gives the Wine command. A native Linux build Steam installed (Snakebird's,
for one) is refused as a `linux` install: fumarole has no Linux steamclient.
