# fumarole

An open, native Steam client library. It signs in to your own Steam account and answers a
Steamworks game's licence questions honestly: ownership comes from the account's licence list on
Steam's servers, and app ownership, encrypted app and auth session tickets are requested from
Steam's servers. An app the account does not own fails as it does under Steam. It is not an
emulator and never invents ownership or tickets.

Status: first proof. See `docs/project-state.md`.

## Build

`./run.sh` provisions the pinned dependencies (abseil, protobuf) into a shared prefix, then
configures and builds with Clang and Ninja into `build/agent`, and the Windows steamclient into
`build/windows-x86` and `build/windows-x64`. It needs libcurl, zlib, libpng
and libqrencode development files; xz (liblzma), zstd and mbedTLS are provisioned like abseil and
protobuf. libcurl must have WebSockets (wss), which Steam's servers are reached over. Apple's
libcurl has none, so on macOS `brew install curl libpng qrencode`; the build picks
Homebrew's curl over Apple's on its own.

Windows games under Wine: the Windows trees build `steamclient.dll`, `steamclient64.dll` and
`fumarole-launch.exe` with a pinned llvm-mingw that `./run.sh` downloads (see `docs/steamclient.md`).
The Windows trees copy them into `build/agent/src/windows`, beside `fumarole`, where
`fumarole launch` finds them.

Games' own Linux builds: on Linux `./run.sh` also builds `steamclient.so` (x86_64 and i386) in a
podman image (`tools/containers/linux-steamclient`, built on first use) into
`build/agent/src/linux`; it needs podman.

For another program's package, `uv run --frozen python -m tools.fumarole_tools.package` writes
`build/package/fumarole-<commit>-linux-x86_64.tar.xz`: a `fumarole` with its libraries inside, for glibc
2.39 or newer, its steamclients beside it and the licences of all of it. On a Mac it writes
`fumarole-<commit>-macos-arm64.tar.xz`, for macOS 13.3 or newer on Apple silicon. The releases hold these files.

## Use

    fumarole auth [--qr PNG]    # QR sign-in with the Steam mobile app; QR PNG in scratch/auth/qr.png or PNG
    fumarole auth --from-steam  # reuse the desktop Steam client's saved login on this machine
    fumarole auth --export      # print the stored sign-in (else the desktop client's) as one JSON line, a secret
    fumarole auth --import      # sign in with a line `auth --export` printed elsewhere, read on stdin
    fumarole auth --status      # the stored account's name, offline; exit 1 when none is stored
    fumarole list [--json]      # owned games: app id and name; --json adds the systems each ships for
    fumarole web-session        # JSON {steamid, steamLoginSecure}: the account's Steam web login, a secret
    fumarole ticket <appid>     # request ownership and encrypted app tickets; logs size and validity
    fumarole stats <appid>      # the account's achievements and stats for an app, read-only
    fumarole cloud <appid> [--no-cloud-upload] [--keep local|cloud] [--exited] [--json]
                                # sync the app's Steam Cloud with this machine both ways
    fumarole cloud <appid> --backup DIR
                                # copy the app's whole Steam Cloud into DIR, read-only
    fumarole install <appid> [--os windows|macos|linux] [--library DIR | --into DIR | --path DIR] [--json]
                                # download the app's depots for that OS (default: this one); rerun to resume;
                                # --json prints a progress line a second, then the installed record
    fumarole library --json     # list and updates together, from one sign-in
    fumarole updates [--json]   # each install, fumarole's and the Steam client's, against Steam's public
                                # branch: build, latest build and whether it needs an update
    fumarole update <appid> [--os OS] [--json]
                                # bring an install up to date where it is, fetching only what changed
    fumarole verify <appid> [--json]  # check an install's sizes and SHA-1 against its manifests,
                                      # fumarole's own or the Steam client's
    fumarole repair <appid> [--json]  # fetch whatever verify finds missing or wrong, then verify
    fumarole move <appid> [--os OS] --library DIR [--json]
                                # take an install to another Steam library; rerun to finish a stopped move
    fumarole libraries [--default DIR] [--json]
                                # the Steam libraries here; --default sets where new installs go
    fumarole uninstall <appid> [--os OS]
                                # remove an install and Steam's record of it; files the game wrote stay
    fumarole installed [--json]       # fumarole's installs; --json adds "launchable" (launch runs it here)
    fumarole launch <appid> [--wine WINE] [--wrapper PROGRAM] [--log FILE] [--json] [--no-cloud-upload]
                    [--keep local|cloud] [-- ARGS]
                                # sync the app's cloud, run a Windows install under Wine (or the
                                # host's own macOS or Linux build natively) with fumarole's steamclient,
                                # sync again after it exits;
                                # --json prints the command and environment instead of running it
                                # (no dry run: the prefix is updated and the cloud synced as for a launch)

`auth --from-steam` reads the desktop client's own saved login (the most-recent account in
`loginusers.vdf` and its `local.vdf` ConnectCache refresh token); it is read-only and never starts,
changes or signs out that client. The refresh token lives in `$XDG_CONFIG_HOME/fumarole/account`
(mode 0600) and is printed only by `auth --export`, for a pipe into another machine's `auth --import`.

`uv run --frozen python -m tools.fumarole_tools.install` builds and copies fumarole and its Windows
steamclient (and the host's own: `macos/steamclient.dylib`, or `linux/linux64` and `linux32`
`steamclient.so`) into `~/.local/libexec/fumarole` and links `~/.local/bin/fumarole`, so openSU
finds it and lists the installs `installed --json` marks `"launchable"` as Steam games it launches.

Installs go to the desktop Steam client's library: the one `--library` names, else the one
`fumarole libraries --default` chose, else Steam's own. There they are Steam's installs too: it lists
them, and either client updates, moves or uninstalls them. A build Steam would replace with another
system's (the Windows build of a game with a Linux one, unless Steam is set to run it with Proton) goes to
a folder of its own beside it, which Steam does not list. While Steam runs, a game it has is not changed:
the command exits 69 and says to close Steam; a new game shows at Steam's next start. Without Steam,
installs go to `$XDG_DATA_HOME/fumarole/apps/<os>/<installdir>`. Records and manifests live in
`$XDG_DATA_HOME/fumarole` (see `docs/content.md`). `launch` runs every game in one Wine prefix,
`$XDG_DATA_HOME/fumarole/prefix`, and keeps the steamclient's log in `logs/<appid>.log`
(see `docs/launch.md`). Per-app user data, `ISteamRemoteStorage` files and cloud backups live in
`userdata/<appid>`; Auto-Cloud saves live in the shared prefix. Like Steam, fumarole uploads a game's
saves after it exits (off with `--no-cloud-upload`), backing up each cloud copy first (see
`docs/cloud.md`).

Built with AI assistance (Claude and other LLMs).
