---
id: 31
title: fumarole installs into Steam's library, and the two see each other's games
status: in-progress
created: 2026-12-24
---

# fumarole installs into Steam's library, and the two see each other's games

Asked 2026-12-01 (Fedora) and again 2026-12-24: fumarole and the Steam client share one library. A game either of them
installed belongs to both. Only the launch half was recorded and built then
([launch-steam-installs](launch-steam-installs.md)): fumarole runs what Steam installed, but its own installs went to a
folder of its own in the home drive, where Steam does not see them. On the user's PC the library is
`/mnt/Boy/SteamLibrary`, and it is the default for new installs.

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

On Fedora: I Am Fish and Hello Neighbor in `/mnt/Boy/SteamLibrary` start through fumarole; with the Steam client started
afterwards, both are listed as installed with nothing to download; a small game installed by fumarole likewise, and
uninstalled again leaves the library as it was.
