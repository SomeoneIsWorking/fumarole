# A Windows game Steam installed is refused as a Linux install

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
