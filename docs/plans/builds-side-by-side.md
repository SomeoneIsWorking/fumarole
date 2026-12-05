# Keep every OS build of a game installed

Status: built 2026-12-05. Fedora: in a scratch data dir, Snakebird's Windows and macOS builds sit
side by side (`apps/{windows,macos}/Snakebird`), each verifying `0 missing, 0 wrong`, and
`uninstall --os macos` leaves the Windows build verifying. The real data dir's eight records
moved to `installed/<appid>/windows.vdf`, and Dust then reached its title from its recorded
folder.

## What the user asked (2026-12-05, Mac, relayed by dxmt-mac)

After being told fumarole keeps one install per app: "Maybe it's possible to just swap binaries and
keep the older ones".

Case: Dust (236090) on the Mac. The Windows build (depot 236091) is the XNA test case for the Mac
runner and DXMT; the native macOS build (depot 236093, FNA) also runs. `install 236090 --os macos`
removed the Windows files, and installing Windows again removed the macOS ones (`docs/content.md`).
Painted Wall's details page already has a Build row (`choosesBuild`) to pick between builds.

## Design

- One record per app and OS: `installed/<appid>/<os>.vdf`. The store moves an old
  `installed/<appid>.vdf` to its OS's name the first time it opens the directory.
- Each build has its own folder, so two builds never write over each other's files. A new install
  goes to `<apps root>/<os>/<installdir>`. A recorded build keeps its folder.
- `install`, `launch`, `verify` and `uninstall` take `--os`. Without it, `uninstall` removes every
  build. The others use the app's preferred build: the host's own OS if installed, else Windows,
  else the only one. `install` with no build recorded uses the host's OS.
- Installing one OS's build never touches another OS's build.
- Shared-install depots (`Steamworks Shared`) are recorded per OS like any app, and a launch reads
  the redistributables of the OS it launches.
- Cloud sync at launch uses the launched build's folder.

Cost: disk. Each build is a full copy (Dust is about 1.4 GB per build), and content both builds
share is fetched again.
