# Content (`src/content/`)

Owns downloading an app's depots from Steam's content servers into an install directory, the
record of what is installed, checking an install against it, and sharing the desktop Steam client's
libraries (see Steam's libraries). Each OS's build of an app is its
own install, with its own record and folder; a game can have its Windows and macOS builds side by
side.

## install

`fumarole install <appid> [--os windows|macos|linux] [--library DIR | --into DIR | --path DIR] [--json]`

1. Licences (`account::Licences`) must grant the app; a free app without one gets its free licence
   first (`obtain`). PICS app info (`account::ProductInfo`) gives
   `depots`, `common/name`, `config/installdir` and `depots/branches/public/buildid`.
2. Depot choice (`depots.*`): every numeric child of `depots` whose `config/oslist` contains the OS
   (default: the preferred installed build's, see Records, else the host's), whose `config/osarch` is `64` and whose `config/language` is `english`, when
   those keys are present; `lowviolence` depots and those of Steam China (`config/realm`) are skipped. Depots with `sharedinstall`
   (Steamworks redistributables such as 228990/229000) are not the game's: see step 8. A depot must appear in an active licence's package `depotids`
   (or `appids`). The manifest is `manifests/public/gid` (or the branch's value in older app info);
   `depotfromapp` names the app whose keys cover the depot.
3. Per depot (`content_service.*`, over the CM): `ClientGetDepotDecryptionKey` (EMsg 5438/5439)
   gives the 32-byte AES key; `ContentServerDirectory.GetManifestRequestCode#1` gives a short-lived
   code; `ContentServerDirectory.GetServersForSteamPipe#1` (cell from the logon response) lists
   content servers.
4. Servers (`cdn.*`): `SteamCache` and `CDN` entries allowed for the app, least weighted load first,
   `vhost` over HTTPS when `https_support` is `optional` or `mandatory`. A transport error or 5xx
   rotates to the next server (6 attempts); a 4xx fails. CDN auth tokens (needed on 403 by some
   third-party CDNs) are not requested yet.
5. Manifest (`manifest.*`): `GET depot/<depot>/manifest/<gid>/5/<code>` is a ZIP with one entry
   (`lucent::zip::read_single_entry`) holding sections `u32 magic, u32 size, protobuf`: payload
   `0x71F617D0` (`ContentManifestPayload`), metadata `0x1F4812BE`, signature `0x1B81B817`, end
   `0x32C415AB`. With `filenames_encrypted`, each name and link target is base64 (trailing newline)
   of Steam's symmetric scheme (`crypto::symmetric_decrypt`) with the depot key, NUL-terminated.
   Names use `\` separators; a name that is absolute or has `..` is refused.
6. Chunks (`chunk.*`, `depot_download.*`): `GET depot/<depot>/chunk/<sha1 hex>`; symmetric decrypt;
   then `VZa` (VZip: 7-byte header, 5 LZMA properties, raw LZMA1 decoded by liblzma's
   `LZMA_FILTER_LZMA1EXT` with the footer's size, 10-byte footer `crc32 size "zv"`), `VSZa` (VZstd:
   8-byte header, a zstd frame, 15-byte footer `crc32 size ? "zsv"`) or `PK\3\4` (a one-entry ZIP).
   The output must have the manifest's `cb_original` and Adler-32 seeded with 0 equal to its `crc`.
   Chunks are deduplicated by SHA-1 within a depot and fetched by 16 threads, each with its own
   keep-alive HTTP handle; every target `(file, offset)` is written with `pwrite`.
   A copy nearby (`nearby_source.*`): with `FUMAROLE_NEARBY=<url>` each chunk of the app's own depots is
   asked for first at `<url>/<file in the game>` with a `Range` for its bytes. Only a `206` of the right
   size and SHA-1 counts; anything else comes from Steam. Four misses in a file end the asking for that
   file, five failures to answer in a row end it for the install. openSU sets it to a server on the
   device's loopback that reads a paired device's install.
7. Files: directories are created, files created at their manifest size; afterwards permissions
   follow the flags (`0x20` executable: a+x; `0x8` read-only: no write bit), `0x200` symlinks
   point at the link target with `/` separators. Windows-only flags (hidden) are ignored. A file
   that starts like a program (Mach-O, universal Mach-O, ELF, `#!`) gets a+x as well: Mac depots
   leave the flag clear on their binaries (Snakebird's game binary and `libsteam_api.dylib`).
8. Shared depots (`depots.*` `shared_depots`): the app's `sharedinstall` depots for the platform,
   grouped by their `depotfromapp` (228980, Steamworks Common Redistributables), are fetched the
   same way into that app's folder, `<data>/apps/<os>/Steamworks Shared` (its `installdir`), and
   added to that app's record for the OS, as Steam does. Only the depots some installed game lists are fetched.
   `redistributables.*` turns them into the `installscript.vdf` files the launch runs
   (`docs/launch.md`).

   Installing another OS's build leaves the installed builds alone.

Resume: the install record is written with state `installing` before any download. Running
`install` again (same app and OS; the recorded path is reused) re-plans: for a file already on disk, each
chunk whose range is inside it and whose bytes pass the Adler-32 check is kept; only the rest is
fetched. The same pass repairs a damaged file.

Where it goes: `--path`; else where the build already is, as fumarole's install or Steam's; else its
place in the Steam library `--library` names, the one `fumarole libraries --default DIR` chose
(`<config dir>/library`), or Steam's own first. `--into DIR` is
`--library DIR` for a Steam library and `DIR/<installdir>` for any other folder, for a front end that lets
the player name either. Without Steam it is `<data>/apps/<os>/<installdir>`.
What fumarole installs for itself (shared depots, the signed steamclient of appid 1007) always goes
under `<data>/apps`. One command at a time works on an app (`installed/<appid>.lock`).

## Steam's libraries

`steam_libraries.*` owns them; `steam_installs.*` reads and composes Steam's manifest,
`steamapps/appmanifest_<appid>.acf`; `installs.*` joins fumarole's records with Steam's.

**Which build is Steam's.** Steam's manifest names no OS: only its depot ids tell a Windows build from
a Linux one. Which one Steam downloads on Linux is decided outside it: by the player's tool for the app
(`config/config.vdf`, `CompatToolMapping/<appid>/name`), else Valve's
(`extended/app_mappings/<appid>/tool` in the app info of 891390), else the native build where there is
one. A Proton tool means the Windows build. (Read 2026-12-24 from the 46 manifests of a Fedora desktop:
Borderlands 2 has its Windows depots by the player's choice and Hollow Knight by Valve's, and neither
manifest differs from a native one in any key.) `SteamLibraries::keeps` applies this: the build Steam has
installed, else the one it would download.

- A build Steam keeps goes to `common/<installdir>` and gets Steam's manifest: one install, both
  clients' own.
- Any other goes to `common/<installdir> (<os>)` beside it, with no manifest, so neither client writes
  over the other's.

**The manifest** (`app_state`) has the keys Steam writes for a finished install, without those about its
last download: the shape Steam's own have when `DownloadType` is 0. `installdir` is app info's
`config/installdir`; `SizeOnDisk` the depots' sum; `SharedDepots` the app's `sharedinstall` depots for
the OS; `InstallScripts` the first file of each depot flagged `0x100`; `LastOwner` the account. An
earlier manifest's `LastPlayed`, `LastOwner`, `UserConfig` and update settings are kept, and its
language is the one fumarole installs. The record holds what the manifest needs (`steam` block) and the
manifest itself (`AppState` block).

**Order.** An install or update saves its record as `installing`, removes the manifest, changes the
files, writes the manifest (whole, by rename), then marks the record `installed`. Stopped in between, no
manifest is there for Steam to act on, and the next run goes on.

**While Steam runs** (`steam_client.*`: a process of this user whose program is `steam`), an install it
has a manifest of is not changed: the command exits 69 with nothing touched. A game new to Steam gets
its manifest at once, and Steam reads it at its next start. An install Steam has not finished
downloading, or follows a beta branch of, is refused too.

**Seen by the other.** A record whose install Steam updated reads as Steam's manifest has it. One whose
manifest is gone, or is now another OS's build, is no longer listed. A record on a drive that is not
there stays as it was.

## move

`fumarole move <appid> [--os OS] --library DIR [--json]` (`install_move.*`) takes a finished install,
fumarole's or Steam's, to another library.

1. The target must not be another app's folder, or Steam's other build. If something is there already,
   every file the install has must be missing or the same; else nothing is changed.
2. On one drive the folder is renamed. Across drives the record notes `movingto`; each file is written
   beside its place, synced, read back and compared, then named; a file already there is compared and
   kept. The old folder must still be as it was at the start, else the move stops there.
3. Steam's old manifest goes, the new one is written, and the record points at the copy with the old
   folder as `movedfrom`.
4. The old folder's files that the copy has are removed; anything else in it stays.

Stopped anywhere, the folder the record names is whole, and the same command finishes the move. Moving
an install to where it is only gives it Steam's manifest.

## libraries

`fumarole libraries [--default DIR] [--json]` lists the Steam libraries that are there, with free space
and the default for new installs, which `--default` sets.

## Records

Under the data directory (`$XDG_DATA_HOME/fumarole` on Linux, Lucent's user-data directory on
macOS): `installed/<appid>/<os>.vdf`, one per build (KeyValues: appid, name, path, os, arch,
language, buildid, state `installing`/`installed`, depots with manifest gid and size), and
`manifests/<depot>_<gid>.manifest` (the manifest with clear names, same sectioned format). Opening
the store moves a record of the older one-build layout, `installed/<appid>.vdf`, to its OS's name;
its folder stays.

A command given no `--os` takes the app's preferred build: the host's OS if installed, else Windows,
else the first recorded (`preferred_build`).

## installed

`fumarole installed [--json]` lists every build fumarole has a record of, as Steam's manifests on
this machine say it is now, with no network and no account (`Installs::all`), by appid, then OS. A game
in both clients' records is one entry. Installs only Steam has a record of are not in it: their OS is not
known without app info; `updates --json` has them. Text: `appid os state path`, tab-separated.
JSON: one array of `{"app_id","name","os","path","state","build_id","launchable","library","steam"}`, `state` being
`installed` or `installing`, `library` the Steam library the folder is in (`""` outside them) and
`steam` whether it is Steam's install too. Front ends list installs with it rather than reading `installed/`. Painted Wall (5bccd42e) reads only this output; the JSON fields are a contract with it, so
any change goes to its agent before it lands.

## verify

`fumarole verify <appid> [--os OS] [--json]` loads the build's record and its saved manifests and checks that every
directory and symlink exists and every file has the manifest size and SHA-1 (`sha_content`; empty
files by size). Exit status 0 only when nothing is missing or wrong and the install completed.

## uninstall

`fumarole uninstall <appid> [--os OS]` removes the files the build's manifests list and the
directories left empty (`install_removal`), then the build's folder when nothing else is in it, Steam's
manifest of it and its record. Steam's `compatdata`, `workshop` and other games stay. Without `--os`
every build fumarole has goes; where it has none, Steam's install does. Files the game wrote there (saves) stay, and the
folder with them. fumarole's saved manifests stay. Manifests it lacks (a build Steam installed or updated) are fetched
first, which signs in.

## Check it

`build/agent/tests/steam_library_test DIR` runs the library rules, uninstall and moves killed at many
points on a made-up Steam under DIR.

`fumarole install 357300 --os windows --path scratch/install/Snakebird` logs the depot, chunks to
fetch and MiB/s every 5 s; `fumarole verify 357300` reports `0 missing, 0 wrong`. Interrupt an
install and run it again: the plan line reports chunks `already on disk`. Uninstall a copy: a data dir under `scratch/` (`XDG_DATA_HOME`) holding the
record with its `path` pointed at a copied folder, plus the manifests; `fumarole uninstall <appid>`
logs the files removed and leaves only what the build did not install.

Two builds: in a scratch data dir (`FUMAROLE_DATA_DIR`), `install 357300 --os windows` then
`install 357300 --os macos` leaves `installed/357300/{windows,macos}.vdf` and
`apps/{windows,macos}/Snakebird`; `verify 357300 --os windows` and `--os macos` each report
`0 missing, 0 wrong`, and `uninstall 357300 --os macos` leaves the Windows build verifying.
