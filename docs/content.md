# Content (`src/content/`)

Owns downloading an app's depots from Steam's content servers into an install directory, the
record of what is installed, and checking an install against it. Each OS's build of an app is its
own install, with its own record and folder; a game can have its Windows and macOS builds side by
side.

## install

`fumarole install <appid> [--os windows|macos|linux] [--path DIR] [--json]`

1. Licences (`account::Licences`) must grant the app; a free app without one gets its free licence
   first (`obtain`). PICS app info (`account::ProductInfo`) gives
   `depots`, `common/name`, `config/installdir` and `depots/branches/public/buildid`.
2. Depot choice (`depots.*`): every numeric child of `depots` whose `config/oslist` contains the OS
   (default: the preferred installed build's, see Records, else the host's), whose `config/osarch` is `64` and whose `config/language` is `english`, when
   those keys are present; `lowviolence` depots are skipped. Depots with `sharedinstall`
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

## Records

Under the data directory (`$XDG_DATA_HOME/fumarole` on Linux, Lucent's user-data directory on
macOS): `installed/<appid>/<os>.vdf`, one per build (KeyValues: appid, name, path, os, arch,
language, buildid, state `installing`/`installed`, depots with manifest gid and size), and
`manifests/<depot>_<gid>.manifest` (the manifest with clear names, same sectioned format). Opening
the store moves a record of the older one-build layout, `installed/<appid>.vdf`, to its OS's name;
its folder stays. A new build's folder is `<data>/apps/<os>/<installdir>`.

A command given no `--os` takes the app's preferred build: the host's OS if installed, else Windows,
else the first recorded (`InstallStore::load`).

## installed

`fumarole installed [--json]` lists every recorded build from the store alone, with no network and
no account (`InstallStore::all`), by appid, then OS. Text: `appid os state path`, tab-separated.
JSON: one array of `{"app_id","name","os","path","state","build_id"}`, `state` being `installed`
or `installing`. Front ends list installs with it rather than reading `installed/`. Painted Wall (5bccd42e) reads only this output; the JSON fields are a contract with it, so
any change goes to its agent before it lands.

## verify

`fumarole verify <appid> [--os OS] [--json]` loads the build's record and its saved manifests and checks that every
directory and symlink exists and every file has the manifest size and SHA-1 (`sha_content`; empty
files by size). Exit status 0 only when nothing is missing or wrong and the install completed.

## uninstall

`fumarole uninstall <appid> [--os OS]` removes the files the build's manifests list and the
directories left empty (`install_removal`), then the build's folder when nothing else is in it,
then its record. Without `--os` every build goes. Files the game wrote there (saves) stay, and the
folder with them. The manifests stay. A build fumarole did not install is refused.

## Check it

`fumarole install 357300 --os windows --path scratch/install/Snakebird` logs the depot, chunks to
fetch and MiB/s every 5 s; `fumarole verify 357300` reports `0 missing, 0 wrong`. Interrupt an
install and run it again: the plan line reports chunks `already on disk`. Uninstall a copy: a data dir under `scratch/` (`XDG_DATA_HOME`) holding the
record with its `path` pointed at a copied folder, plus the manifests; `fumarole uninstall <appid>`
logs the files removed and leaves only what the build did not install.

Two builds: in a scratch data dir (`FUMAROLE_DATA_DIR`), `install 357300 --os windows` then
`install 357300 --os macos` leaves `installed/357300/{windows,macos}.vdf` and
`apps/{windows,macos}/Snakebird`; `verify 357300 --os windows` and `--os macos` each report
`0 missing, 0 wrong`, and `uninstall 357300 --os macos` leaves the Windows build verifying.
