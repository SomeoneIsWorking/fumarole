---
id: 31
title: fumarole installs into Steam's library, and the two see each other's games
status: in-progress
created: 2026-12-24
updated: 2026-12-25
---

# fumarole installs into Steam's library, and the two see each other's games

Asked 2026-12-01 (Fedora) and again 2026-12-24: fumarole and the Steam client share one library. A game either of them
installed belongs to both. Only the launch half was recorded and built then
([launch-steam-installs](launch-steam-installs.md)): fumarole runs what Steam installed, but its own installs went to a
folder of its own in the home drive, where Steam does not see them. On the user's PC the library is
the second drive's Steam library, and it is the default for new installs.

## Design

- **Where a game goes.** `install` without `--path` puts it in `<library>/steamapps/common/<installdir>`: the library
  that holds it already, else the one chosen (`--library DIR`, or the config's), else Steam's own first one. With no Steam
  library on the machine, fumarole's own `apps/` stays the place.
- **Steam sees it.** A finished install or update writes `steamapps/appmanifest_<appid>.acf` as Steam would for the same
  build (fully installed, build, depots and their manifests, size, owner, language), whole or not at all. An unfinished
  one leaves no manifest that would have Steam take over the download.
- **One install, not two.** A game Steam installed and one fumarole installed in the library are the same install: an
  update by either is seen by the other, and `installed --json` names it once.
- **Another OS's build** is a different install. Where Steam has the Linux build and fumarole the Windows one, or Steam
  would replace a Windows build by the native one, neither writes over the other's folder or manifest.
- **While Steam runs** it keeps its manifests in memory: nothing of its own is changed under it, and the player is told
  what waits for its next start.
- **Uninstall** removes the files and the manifest. Steam's `compatdata`, `workshop` and other games stay.
- **Moving.** `move APPID --library DIR` takes an existing install there: copied, compared, recorded, then the old one
  removed, and it can be stopped and run again without loss.
- openSU's folder for Steam games is a library too: it passes `--library`, offers the machine's libraries, and shows a
  game installed there once.

## Proof

On Fedora: I Am Fish and Hello Neighbor in the second drive's Steam library start through fumarole; with the Steam client started
afterwards, both are listed as installed with nothing to download; a small game installed by fumarole likewise, and
uninstalled again leaves the library as it was.

## Progress

2026-12-24: fumarole's side is built ([content.md](../content.md), Steam's libraries, `move`): `install --library`,
`libraries --default`, `move`, `uninstall` and `update` of either client's install, Steam's manifest written and
withdrawn around every change, exit status 69 while Steam runs and has the game. Shown on a made-up Steam with copies of
Zuma's Revenge and Snakebird, without signing in: moves across drives killed at many points and finished by a rerun, the
build Steam would not keep put beside, uninstall leaving the library as it was (`tests/steam_library_test.cpp` covers the
same rules with a made-up game).

Found while building it:

- Steam's manifest names no OS. Which build Steam keeps comes from `config.vdf`'s and Valve's Proton mappings, so a
  build is Steam's only where those agree.
- Another OS's build needs a folder name of its own: `common/<installdir> (<os>)`.
- Steam's own library is the one in its folder, so the second drive's Steam library becomes the default through
  `fumarole libraries --default`.
- fumarole's depot choice took Steam China's depots too ([issue 32](../issues/steam-china-depot-installed.md)).
- 2026-12-24: `install --into DIR` takes the folder a front end's player named: a Steam library is shared, any other
  folder gets the game's own folder. openSU passes its Steam install folder this way.

- 2026-12-25: a real download into a made-up Steam's library (Snakebird, 33 MiB fetched). With Steam set to run its Windows
  build it went to `common/Snakebird` with a manifest that has the fields and values Steam's own has for that game
  here, `verify` found every file right, and `uninstall` left the library as it was. With Steam's own default, which would
  run the Linux build, it went to `common/Snakebird (windows)` without a manifest.

Open: the Steam client reading a manifest fumarole wrote with nothing to download (the shared redistributables it lists
stay in fumarole's own folder, so Steam may fetch those); the Proof above on the user's library; openSU's side.
