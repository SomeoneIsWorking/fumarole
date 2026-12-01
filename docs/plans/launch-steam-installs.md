# Launching games Steam installed

Status: planned.

Asked by the player (2026-12-01, Fedora), after openSU could not run Snakebird hidden because Steam
had installed it:

> And it shouldn't matter if a game is installed via steam or fumarole, fumarole should be able to
> use games installed via Steam

`fumarole launch <appid>` runs a game Steam installed as it runs its own: found through Steam's
libraries (`libraryfolders.vdf`, `steamapps/appmanifest_<appid>.acf`, `common/<installdir>`), with
fumarole's steamclient and the player's Wine, Steam not running. Steam's files are only read;
fumarole writes no record into Steam's library and never changes the install.
