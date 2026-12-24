# A Windows game Steam installed is refused as a Linux install

Status: fixed (2026-12-04, again 2026-12-24).

Found 2026-12-04 (Fedora desktop) while switching Painted Wall's Steam to fumarole, after the
user's "You can switch fedora to fumarole too": Guacamelee! Super Turbo Championship Edition
(275390), installed by the desktop Steam under Proton, did not start.

## Observed

`fumarole launch 275390 --json` printed "app 275390: Steam's linux install at
.../DrinkBox_Game4" and "app 275390 is a linux install, which does not launch on this system".
The folder holds `Game.exe`; the app's `common/oslist` is `windows`.

## Cause

`src/content/steam_installs.cpp:record_of` takes the OS from the first installed depot whose
`config/oslist` names one OS and otherwise falls back to the host's. Guacamelee's installed depots
(275391, 275392) name none; only the app's `common/oslist` says `windows`.

## Expected

An install whose depots name no OS takes the app's own OS list when it names one, then the host's.

## Fix

`record_of` takes the app's `common/oslist` when no installed depot names an OS. The launch then
failed on `names game.exe, which is not in ...`: app info names `game.exe`, the file is `Game.exe`.
`wine_launch.cpp:install_relative` now resolves each path part ignoring ASCII case when the exact
name is missing, as Windows does. `fumarole launch 275390 --json` reads "Steam's windows install"
and plans `...\DrinkBox_Game4\Game.exe`; under Wine the game then stops at
[SteamClient014](steamclient-old-interfaces.md).

## Again, 2026-12-24

With a new data folder, `launch 3620` (Zuma's Revenge, in Steam's library) read "Steam's linux install" and ran
`ZumasRevenge.exe` without Wine, which ended with 127. Neither its depot nor the app names a system; `list` and
`install` take such an app as Windows (`account::app_oslist`), but `record_of` read only `common/oslist` and fell back to
the host's. It asks `app_oslist` now (`steam_library_test`).
