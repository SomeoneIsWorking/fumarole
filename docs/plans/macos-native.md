# macOS builds of games, as a choice beside the Windows build

Status: built and checked with Snakebird (`docs/launch.md`, Native macOS games). openSU's side (the choice on the details page) is the `openSU` agent's.

## What the user asked (2026-11-24)

"We should also be able to install macOS versions for games that are available on macOS via
fumarole, but it should be an option, because some games are ported to macOS badly and I'd rather
play the Windows version."

So per game: the Windows build under Wine (today's only path) or the game's own macOS build, the
player's choice, remembered per game. fumarole provides both; openSU (its `openSU` agent's area)
shows the choice on the details page and remembers it.

## What exists

- `fumarole install <appid> --os macos` already downloads a game's macOS depots (Snakebird's was
  fetched and verified, `docs/project-state.md`).
- `fumarole launch` refuses a non-Windows install (`docs/launch.md`).
- The steamclient is built for Windows only (`src/CMakeLists.txt`, `if(WIN32)`).

## What a macOS game needs

A macOS `libsteam_api.dylib` (Snakebird's, SDK 1.32 era, universal i386 + x86_64) does not read a
file or a registry key to find Steam. Its strings: `com.valvesoftware.steam.ipctool`,
`[S_API FAIL] SteamAPI_Init() failed; ipcserver GetSteamPath failed.`, `steamclient.dylib`,
`SteamClient017`. It asks the running Steam client over the Mach bootstrap service
`com.valvesoftware.steam.ipctool` for Steam's path, then loads `<path>/steamclient.dylib` and calls
`CreateInterface`.

So fumarole needs:

1. A `steamclient.dylib` built from `src/steamclient` for macOS: x86_64 at least (many Mac ports
   are Intel-only and run under Rosetta, Snakebird's among them) and arm64 for native ones, as a
   universal binary. The vtable code is the same Itanium ABI as Linux's; the x86 thiscall paths do
   not apply.
2. The `GetSteamPath` answer on `com.valvesoftware.steam.ipctool`, from `fumarole launch` for the
   game's run. The message format is not known yet: read it from `libsteam_api.dylib`
   (`SteamAPI_Init`'s ipcserver client) with Ghidra, then check against a newer SDK's dylib. While
   Valve's Steam runs it holds that service name, so a native launch refuses with a clear reason
   then, or the game uses Steam's own client.
3. `launch` for a macOS install: the `config/launch` entry for `macos`, the `.app` bundle's
   executable (or the entry's binary) run directly, with `SteamAppId` set, the cloud sync the same
   as for Wine games.
4. `list --json` saying per game whether a macOS build exists (`config/oslist`), and the install
   record's `os` saying which one is installed, so openSU can offer the choice and show which is on
   disk.

## Contract for openSU (to send when built)

- `fumarole list --json`: each game's `os` array (from `config/oslist`) is what openSU reads for
  "has a macOS build".
- `fumarole install <appid> --os macos|windows --json` (the final `installed` line carries `os`)
  and `fumarole launch <appid> [--wine W] [--json]`, the launch picking the native path from the
  install record's `os`. `launch --json` carries `os` too, and for `macos` its `command` is
  fumarole's own `steam-host`, run as it is.
- Both builds may not sit in one folder: installing the other OS replaces the install, as Steam
  does when its platform setting changes.
