# Launch (`src/launch/`)

`fumarole launch <appid> [--os OS] [--option KEY] [--wine WINE] [--wrapper PROGRAM] [--desktop SPEC]
[--log FILE] [--json] [--progress] [--make-program] [--no-cloud-upload]
[--keep local|cloud] [-- game arguments]` starts an app that `fumarole install` put on disk, or that the desktop Steam client installed: a Windows
install under Wine with fumarole's Windows steamclient (`docs/steamclient.md`), or the host's own
build natively: a `macos` install on macOS with `steamclient.dylib`, a `linux` install on Linux
with `steamclient.so` (Native games, below). Any other build is refused
(`launch::launches_here`).

## Steps

1. The build's install record (`docs/content.md`; `--os` names the build, else the preferred one)
   must exist and be complete. A game cloud-syncs its game-folder saves against that build's
   folder. With no fumarole build of the app at all, Steam's install is used, read from its libraries and never changed (`content/steam_installs.*`: each of
   `Config::steam_roots`' `steamapps/libraryfolders.vdf`, then `appmanifest_<appid>.acf` with
   StateFlags fully installed, the game in `steamapps/common/<installdir>`). Steam's manifest does
   not name the build's OS, so it is the `oslist` app info gives an installed depot (a Windows
   build Steam installed for Proton is `windows`), else the app's `common/oslist` when it names one
   OS (Guacamelee's depots name none), else the host's. It must be a `windows` install or the
   host's own OS; its `os` picks the path. Steam need not run.
2. Sign in and read the app's PICS info, beside the licences, as Steam takes most of a second for either. `launch_option.*` picks the entry of `config/launch` that
   Steam starts on the public branch without asking: `config/oslist` and `config/osarch` match the
   install's platform (`content::targets`), no `config/betakey`, not `config/steamdeck` 1, every
   `config/ownsdlc` app owned; then type `default`, `option1`, `option2`, ..., then untyped or
   `none`, first in key order on a tie. `--option KEY` starts another of the
   options `library --json` and `updates --json` list per install (`launch`: key and description,
   best first): the `default` and `optionN` entries, which Steam asks about, and any other program an
   untyped entry describes, such as a configuration tool, which Steam keeps in the game's menu. A launcher is passed over
   with `FUMAROLE_PROGRAM_SWAPS=Launcher.exe|re5dx9.exe` in the caller's environment, FROM and TO alternating, joined by `|`:
   FROM in the option's program is TO, its arguments and working directory staying, unless the install has no such program.
   Which games need it is the caller's to know (openSU's lists). The same session signals the launch to Steam Cloud and
   syncs the app's cloud files (`docs/cloud.md`), and beside it records its Workshop subscriptions (`docs/workshop.md`; a failure there is a warning); a failed sync fails the launch, conflicts stop it
   with exit status 3 until `--keep local|cloud` settles them. The session stays open
   beside the game for the exit sync (`cli/launch_session.*`).
3. `wine_launch.*`:
   - Wine: `--wine` (a path, or a name looked up on PATH), else `wine` on PATH. Which Wine build
     to use (system, a bundled runner) is the caller's choice. `--wrapper PROGRAM` runs the Wine
     command's arguments through PROGRAM instead of `wine`, with the same environment: Painted Wall
     passes umu-run under a Proton build, so Proton's own launcher sets up the prefix (DXVK,
     VKD3D-Proton, protonfixes; it only adds files the prefix lacks) and starts
     `fumarole-launch.exe` as it is. `--wine` still names the build's `wine` for the prefix checks
     below. With Microsoft's `mscoree` in the prefix, `PROTON_USE_XALIA=0`: Proton's
     Xalia is a .NET 4.8 program and would ask to download it
     (`docs/issues/xalia-asks-for-dotnet-48.md`). With a bare Proton `wine` the game gets Wine's own wined3d
     (`docs/issues/proton-runner-without-dxvk.md`).
   - Prefix: `<data>/prefix`, one for every game (`wine_prefix.*`, which also maps the Windows
     user's folders for Auto-Cloud files). Proton's Wine names the user `steamuser`, every other the
     login name; both names lead to one folder (Lucent's `wine_prefix`, as umu links them), so a change of
     Wine build moves no save. The folder is made before Wine starts, with its own `Documents`,
     `Desktop` and the like, which a plain Wine would link to the player's. A prefix with a folder
     for each name has the login's merged into `steamuser`'s once (of two different files the newer
     stays, the older is `<name>.older-<login>`), what games wrote through its links copied from the
     player's folders, and the rest kept as `<login>.before-joined`:
     links, empty folders and files `steamuser` has the same of. It stays until the player deletes it or the
     prefix, which they can once their games show their saves; nothing reads it. The first use folds in the per-app prefixes `<data>/prefixes/<appid>` that
     earlier versions made: the one with the most registry settings becomes the shared prefix, the
     others' `drive_c/users` and `drive_c/ProgramData` files move across (of two different files
     the newer stays, the older is kept as `<name>.older-<appid>`) with their HKCU `Software`
     registry keys, and then they are removed.
     A Wine for another processor than the one that made the prefix cannot open it (on a Mac: the
     arm64 Wine and the Intel builds under Rosetta), so it has `<data>/prefix-arm64` or
     `<data>/prefix-x86_64` beside it (told apart by `kernel32.dll`'s header, in the
     prefix and in the build). Its `users` and `ProgramData` lead to `<data>/prefix`'s, so saves and
     cloud sync have one place. The games' HKCU keys are carried between the `user.reg` files as text
     before each start, the later written staying and a replaced one kept in `user.reg.older`. Games run side by side in it (Games side by side,
     below). Wine populates the prefix on its first start
     (`mshtml=` in `WINEDLLOVERRIDES` keeps the Gecko prompt away; it is added after what the caller's
     own variable says, and Wine takes the last word on a DLL (`dll_overrides.*`); Mono stays on, since a .NET game
     cannot load without `mscoree` and the runner ships wine-mono, until a game's .NET 4.0
     redistributable replaces it).
   - Staging: `steamclient.dll` and `steamclient64.dll` as `fumarole-steamclient.dll` and
     `fumarole-steamclient64.dll` (a Proton runner's loader answers the name `steamclient.dll`
     with its own lsteamclient; `launch/launcher_contract.h`), `fumarole-launch.exe` and `steam.dll`
     (a copy of the 32-bit steamclient, for Steam2 games: `docs/steamclient.md`) from `windows/`
     beside the `fumarole` executable, or from the folder `FUMAROLE_WINDOWS_DIR` names (`Config::windows_binaries_dir`; the Windows build trees copy
     them there) into the prefix's `C:\fumarole`, replaced by rename only when their bytes differ.
   - Redistributables: the `installscript.vdf` of each shared depot the app lists
     (`content/redistributables.*`, `docs/content.md` step 8) go to the launcher in
     `FUMAROLE_INSTALL_SCRIPTS`, Windows paths alternating script and its `%INSTALLDIR%`, joined
     by `|`, with the game's executable in `FUMAROLE_GAME` (`launch/launcher_contract.h`). A listed depot that is not installed is a warning naming
     `fumarole install <appid>`.
   - Command: `wine C:\fumarole\fumarole-launch.exe <Z: path of the executable> <arguments>` (each
     part of an app info path matched ignoring ASCII case when the exact name is missing), the
     option's `arguments` split by Windows command-line rules, then the extra arguments.
   - `--desktop NAME[,WIDTHxHEIGHT[,DRIVER]]` (`wine_desktop.*`) runs that command in a Wine virtual
     desktop: `wine C:\windows\system32\explorer.exe /desktop=SPEC C:\fumarole\fumarole-launch.exe ...`.
     Explorer passes the rest of its command line on unread, so paths and arguments keep their
     quoting. It exits once the desktop's last program has gone, always with 0, so `launch` then
     reports 0 whatever the game's status was. The launcher's own messages do not reach
     stderr through it. `--stop` runs without explorer. When the launcher does
     not answer `--stop`, killing the Wine child ends explorer and not the game: a stop during the
     install scripts takes effect when they end.
   - Before the game, `fumarole-launch` runs those scripts as Steam does
     (`launcher/install_scripts.*`): each `Run Process` entry whose `Requirement_OS` fits
     (`is64BitWindows`, and `OSType`, the one Windows it is for, such as `Windows XP`) and whose
     `HasRunKey` registry key is missing runs its `process N`/`command N` in order (`.cmd`/`.bat`
     through `cmd.exe /c`); exit codes 0, 1638, 1641 and 3010
     (`launcher/installer_status.h`) succeed, and the keys are created once the
     whole script succeeded. A failure stops the launch.
   - The game's own install scripts (the files its manifests flag `0x100`) go to the launcher in
     `FUMAROLE_REGISTRY_SCRIPTS`, in the same form, with the build's language in `FUMAROLE_APP_LANGUAGE`.
     Only the registry values they name are applied (`launcher/script_registry.*`), before the game starts:
     `Registry` once for a script, folder and language (kept under `HKCU\Software\fumarole\InstallScripts`), so a
     setting the player changed since stays, and `Registry If Not Present` for what is missing at every start. A value with
     `%CDKEY%` is left out. Their `Run Process` entries do not run
     ([own-install-script-installers](issues/own-install-script-installers.md)). For a game Steam installed, Steam's own
     record names the scripts (`InstallScripts`).
   - A game whose program Steam makes for one Windows folder starts from a folder of its own, its program made first when
     needed (Programs Steam makes, below).
   - Start check (`launcher/start_channel.*`): such a game also asks the Steam client when it starts, and waits up to 30 s.
     It writes a request into the shared memory `STEAM_DRM_IPC` (semaphores `STEAM_DIPC_CONSUME` and `SREAM_DIPC_PRODUCE`)
     that names its `<game>.<pid>.STEAMSTART` file and an event with its process id. The launcher deletes the file, as Steam
     does, and sets that event, as Proton's `steam.exe` does; a request of another form is left unanswered. It serves only when
     the host set `FUMAROLE_START_CHANNEL`, for an app among the account's licences. The objects are one set per prefix, so with
     two such games at once either launcher may wake for a request: it answers only a process in its own launch's job, and
     hands another's back for up to 5 s before it frees the memory unanswered. `start_channel_check.exe` asks as a game does.
   - When there are scripts, the prefix's `system32` and `syswow64` links are first replaced by
     copies of what they point at (`WinePrefix::own_system_files`): a prefix Proton made links its
     DLLs into the Proton build's read-only files, which no installer can replace, and a delete
     through such a link under Wine removes the runner's file.
   - .NET Framework entries (key under `CommonRedist\.NET\<version>`) under Wine run only for a
     game whose executable (`FUMAROLE_GAME`, not FNA's loader) is a .NET program, one with a CLR runtime header (`launch/pe_image.*`).
     Steam lists them for games that never load .NET too (a Unity game brings its own Mono), and the
     prefix's runtime stands in, as with Proton; the launcher logs `<version> skipped; the game is
     not a .NET program`. A game started through a native launcher that runs a .NET program is
     judged by the launcher. The entries that run (`launcher/dotnet_on_wine.*`) follow winetricks'
     recipe. A Proton runner's `wine.inf` writes
     the `.NET` and `XNA` keys so Steam skips what wine-mono stands in for, so a .NET 4.0 or older
     entry counts as run only while Microsoft's `mscoree.dll` (not Wine's placeholder) is in place.
     Before its installer the prefix is readied: wine-mono's MSI products removed (a product whose
     cached package is gone, an older wine-mono a Proton update left registered, has its
     registration removed first as msizap does, `launcher/msi_registration.*`; one already gone
     with another, as an MSI wine-mono's runtime goes with its support package, is skipped; any
     wine-mono product left afterwards fails the install), Proton's `.NET` and
     `XNA` keys removed, Wine's placeholder `mscoree.dll` deleted from both system directories and
     `mscoree` set native. The installer runs with Windows XP reported, since it lays down
     `mscoree.dll` only on systems before Windows 7, and the entry fails when Microsoft's
     `mscoree.dll` is not there afterwards. Microsoft's .NET then replaces wine-mono for every game
     in the prefix, the user's choice for the shared prefix (`docs/plans/shared-redistributables.md`),
     and a prefix a failed run left with neither runtime is completed the same way. A later .NET
     runs once Proton's keys are gone, with Windows 7 reported, as it takes Windows 10 to ship it
     already. The .NET shim's dialogs are off for every script (`COMPlus_NoGuiFromShim`): DXSETUP's
     Managed DirectX asks for .NET 1.1, and the shim's offer to install it would wait unseen.
   - Working directory: the option's `workingdir` under the install, else the install itself, as Steam has it: Slay the
     Spire's `jre/bin/javaw.exe -jar desktop-1.0.jar` names no `workingdir` and its jar is at the top. `fumarole-launch` starts the game in its own working directory, which Wine maps
     from the host's.
   - Environment over the caller's: `WINEPREFIX`, `WINEDLLOVERRIDES`, `FUMAROLE_CONFIG_DIR` (the
     host config dir with the stored account), `FUMAROLE_DATA_DIR` (the host data dir with the
     app's user data and cloud store), `SteamAppId`, `FUMAROLE_APP_INSTALL_DIR` and
     `FUMAROLE_APP_BUILD_ID` (for ISteamApps), `FUMAROLE_LOG_FILE` (the steamclient's log as a
     `Z:` path; default `<data>/logs/<appid>.log`), `PROTON_DISABLE_LSTEAMCLIENT=1` (a Proton build's
     loader otherwise treats any `steamclient(64).dll` as its front for a running Steam and sends its
     imports to `ntdll`, so Valve's own, which the SteamStub shell loads, fails with error 998), and
     `WINEDLLPATH=<runner>/lib/vkd3d` when the
     runner is a Proton build: its wined3d imports vkd3d from there, and Wine's prefix update copies
     into `system32` only the DLLs on its search path, so without it every Direct3D game fails to
     load `wined3d.dll`.
   - FNA route (`fna_route.*`, plan `docs/plans/xna-on-fna.md`): when the Wine build carries
     FNA's loader (`<runner>/fna/fna-launch.exe`, geproton-mac's `add-fna.sh`) and the game's
     executable is a .NET program with a top-level assembly beside it that references
     `Microsoft.Xna.Framework`, the command becomes `wine C:\fumarole\fumarole-launch.exe <Z: path
     of fna-launch.exe> <Z: path of the executable> <arguments>`. The loader relinks the game's
     assemblies to FNA in memory; nothing on disk changes, so `verify` passes, and the working
     directory stays the game's. The environment adds `FNA3D_FORCE_DRIVER=D3D11`,
     `SDL_VIDEO_MINIMIZE_ON_FOCUS_LOSS=0` and `FNA_LAUNCH_LOG` (`<log dir>/<appid>-fna.log`, the
     loader's and the game's console output). The prefix needs .NET Framework 4, which the game's
     redistributables install. The runner's FNA plays XNA's `.wmv` videos itself (Media
     Foundation through winedmo); fumarole converts nothing.
   - PopCap's Steam wrapper (`popcap_wrapper.*`): a game whose `properties/partner.xml` sets
     `VistaCompliant` gets `-changedir` after its arguments. On Windows 6 and later the wrapper
     otherwise relaunches the game with `-changedir="<folder>\"`, whose trailing backslash escapes
     the closing quote, and the game stops at "Invalid command line parameter: -changedir" (Zuma's
     Revenge, 3620; Plants vs. Zombies has the same wrapper). Given `-changedir`, the wrapper passes
     it first and the game starts. The same defect shows on Windows.
   - PopCap settings (`src/launcher/popcap_prefix.*`): `fumarole-launch` readies the prefix before it
     starts a wrapped game whose `compat.cfg` has `GetAppDefaultRes` (Zuma's Revenge). The wrapper runs
     the game as `popcapgame1.exe` (or `2`, `3`; the names are read from its executable), and the game
     - reads `HiRes` at start from `Software\PopCap\<Game>` but its options write
       `Software\SteamPopCap\<Game>` (`partner.xml` `RegistryKey`): the first becomes a registry
       link to the second, with what it held merged in where the second had nothing;
     - offers Hi-Res from the screen's height, so it gets the `~ HIGHDPIAWARE` layer;
     - offers it only on an NVIDIA or ATI card: on any other, the process gets
       `Software\Wine\AppDefaults\<process>\X11 Driver` `ReportedGpu` = `1002:73df`. Only Wine for
       Android's win32u reads that value; other Wines ignore it.

     Every PopCap game of a prefix runs under the same names, so one without that `compat.cfg` function
     (Zuma Deluxe) has the layer and the GPU removed again. A value that is not fumarole's own stays.
     `popcap_prefix_check.exe` checks all of it in a new prefix.
   - Prefix update (`prefix_update.*`): Wine updates a prefix on the first start of a Wine build it
     was not last updated for (`.update-timestamp` against the mtime of the build's `wine.inf`,
     `WinePrefix::needs_update`). Wine's session starts its drivers before that update has written
     them, so the session that does it has no controllers. The host therefore runs `wine wineboot`
     itself first, with the command's environment, and waits for that Wine session to end
     (`wineserver -w`). Without `-u`: the start updates the prefix already, and `-u` would do it
     twice. Under a wrapper (umu-run) the wrapper sets the prefix up instead, except for the next cases.
   - A prefix counts as made only when it is whole. Wine notes the update in `.update-timestamp` before it begins, so
     the host keeps `.fumarole-making` in the prefix until the setup has ended well and the prefix has `system.reg`,
     `user.reg` and `kernel32.dll` in `system32` and, when the build runs 32-bit programs, in `syswow64`. A prefix
     with that file, or without one of those, is completed at the next start (`is_half_made`): the note is
     removed, so Wine does its whole setup again over what is there, and nothing of the player's is touched. A Wine session the
     stopped setup left is ended first, unless one was already there when it began. What a stopped Proton script left
     is for that script, which copies again without its `creation_sync_guard`. One start at a time does this (`.fumarole-lock`).
   - A build without Mono (`finds_mono`): `mscoree`'s registration opens Wine's installer window and waits for an answer.
     The host looks where the build itself would, by the version and the folders its `mscoree.dll` names, the
     build's `share/wine/mono` and Wine's downloads (`~/.cache/wine`). When none has it, `mscoree=` is in the setup's
     environment only, never in a game's. Gecko is never asked for (`mshtml=`, above).
   - Microsoft's `mscoree` in the prefix (`WinePrefix::has_microsoft_mscoree`): the update registers
     `mscoree` from `rundll32`, where Microsoft's shows a .NET dialog and waits. The host's update
     then adds `mscoree=` to `WINEDLLOVERRIDES`, and `mscorsvw.exe=d` so .NET's native image
     services, which the session starts and which cannot load without `mscoree`, raise no runtime
     box. With wine-mono `mscoree` stays on, since registering it updates wine-mono. All of this
     happens in `prepare`, so a `--json` caller gets an updated prefix too.
4. Without `--json` Wine runs as a child in that directory with that environment and the host waits
   for it; then it signs in again as the launch's client instance, syncs the cloud (no uploads or
   deletes with `--no-cloud-upload`) and signals the exit sync, also after a crash. `launch` exits
   with Wine's status (128 + signal when killed). With `--json` it prints the plan and exits, for
   a program that runs the game itself and then `fumarole cloud <appid> --exited`. It is no dry run:
   everything before the game has happened, the prefix updated and joined, the cloud synced:

       {"app_id":357300,"executable":"...","working_dir":"...","prefix":"...","log":"...",
        "command":["/usr/bin/wine","C:\\fumarole\\fumarole-launch.exe","Z:\\...\\Snakebird.exe"],
        "env":{"WINEPREFIX":"...","WINEDLLOVERRIDES":"mshtml=","FUMAROLE_CONFIG_DIR":"...",
               "FUMAROLE_DATA_DIR":"...","SteamAppId":"357300","FUMAROLE_LOG_FILE":"Z:\\..."},
        "pending_remote_operations":[]}

## Programs Steam makes (`steam_only.*`, `made_programs.*`, `valve_client.*`, `program_maker.*`)

Some older games have Valve's Custom Executable Generation: their depot holds a program with parts missing, which Steam
completes for one Windows folder, and which ends at once in another
([ceg-games-need-steam](issues/ceg-games-need-steam.md) has how it works). `steam_made_files` finds the files: those app
info marks (`config/checkguid`, `config/checkguids`) that hold the name of the start check's channel. A marked game whose
present build no longer has it starts like any other.

For such a game `launch` does, in this order:

1. Looks whether the made program fits (`MadePrograms::fit`): it is whole (SHA-1), of the depot build installed now, and
   made for the inodes the prefix's folders have now: `windows`, its `system32` and `syswow64`, and Steam's folder with
   those at its top. An update, a prefix made anew or a copied prefix fails this, and the
   program is made again by the steps below. That Steam made it at all is read from its `STEAM_MINSTANCE` resource when it is
   taken. The game's own checks are not repeated here: where they lie differs per game.
2. Asks for consent, once per data dir. Without it `launch` prints one line and exits 78 before it tells Steam of the start:

       {"event":"needs-consent","app_id":35130,"download_bytes":13843551}

   The player should be told that Valve's own Steam client files are downloaded (`download_bytes`, 0 when they are here), and
   that Steam's check looks at this Windows prefix: its Windows folder, drives and Steam folder. Launched again with
   `--make-program`, the answer is kept in `<data>/made-programs/agreed`.
3. Fetches what is missing: the program as its depot holds it (`Installer::fetch_files`; an install from Steam holds one
   made for Steam's prefix), and Valve's client files (`ValveClient`: seven files of one pinned version, by byte range from
   Valve's public update server, each checked against a SHA-256 in the code) into `<data>/steam-client`.
4. After the cloud sync and the prefix's setup, runs `fumarole-make-program.exe` in the prefix (`src/program_maker/`). It
   loads Valve's 32-bit `steamclient.dll`, signs in with the stored account, which it gets through a private file it deletes at once (programs under umu-run get no stdin), asks for the
   program and ends; its memory is free before the game starts. Its folder, `C:\fumarole\steam`, looks like a Steam
   with this one game installed. It is on C: because Steam's module opens it by its file index, which Wine finds by searching
   everything on the file system the drive's folder is on: on Z: that was all of `/home`. The same open took
   53 s there and 1 ms on C: (2026-12-25); the library gives the module 100 s, and the first real making ran out of them.
   It runs on no display, names that folder as Steam's in the prefix's registry while it runs, and puts all but `InstallPath` back.
   It ends itself after 240 s, or when its caller closes stdin. However the making ends,
   the folder is emptied; what a killed `fumarole` left goes at the next launch of such a game. The folders at its top stay, for
   every game made in this prefix: the made program checks their file indexes while it is played, and ends when one is
   another or missing. It finds them by `InstallPath`, which the launcher sets again before every game (`launcher/steam_folder.*`). Its talk, and on a
   failure Steam's own log of the making, is in `<data>/logs/<appid>-program.log`.
5. Starts the game from `<data>/made-programs/<appid>/game/<install folder's name>`. A game finds its files beside its
   program, and Windows names the program by the path it was started with, so that folder holds the made program and a link
   to everything else in the install; folders on the way to the program are folders. Wine follows the links, so the
   program's folder and the working directory are the game's as they always were, and the install keeps its own
   program: nothing is written there but what the game itself writes into files that exist. A new file the game makes at the top of its
   folder stays in this one, over later launches; a Steam Cloud rule for the game's folder does not see it. The links follow
   the install at every launch, and `uninstall` removes the folder.

`--progress` writes the steps as JSON lines on stdout, before `--json`'s plan if both are given;
`FUMAROLE_LAUNCH_STEPS=<file>` adds the same lines to a file, for a front end that does not read the output:

    {"event":"making-program","app_id":35130,"step":"game-program","bytes_done":0,"bytes_total":0}
    {"event":"making-program","app_id":35130,"step":"client-files","bytes_done":9254791,"bytes_total":13843551}
    {"event":"making-program","app_id":35130,"step":"signing-in","bytes_done":0,"bytes_total":0}
    {"event":"making-program","app_id":35130,"step":"making","bytes_done":0,"bytes_total":0}
    {"event":"making-program","app_id":35130,"step":"made","bytes_done":0,"bytes_total":0}
    {"event":"program-not-made","app_id":35130,"reason":"Steam refused the sign-in (Steam's result 84)"}

When the program is made already there are none of these. A making that fails exits 76, with the last line and the reason on
stderr; Steam is told the start is over. An app the account does not own is refused before anything is fetched.

A making costs one sign-in beside the launch's own two and the game's. The process the game runs as has a path under the
data dir, not under the install.

On Android the same code runs, with Valve's x86 library under Wine's WoW64 and FEX; that has not been run. What differs: it is
slower, and the times above may not be enough; the runner has to have a `wineserver` beside `wine`; the data dir has to
be on a file system with links, which the app's own storage is.

## Native games (`native_launch.*`, `steam_host.*`)

`launch` on an install of the host's own OS runs `<fumarole> steam-host <options> -- <executable>
<arguments>`; `fumarole steam-host` stands in for the Steam process the game's libsteam_api looks
for and runs the game as a child in its own process group. A SIGTERM, SIGINT or SIGHUP is passed
to the group, SIGKILL follows after 5 s, and the host exits with the game's status. The working
directory is the option's `workingdir`, else the directory holding what the option names. The
environment is `FUMAROLE_CONFIG_DIR`, `FUMAROLE_DATA_DIR`, `SteamAppId`, `SteamGameId`,
`FUMAROLE_APP_INSTALL_DIR`, `FUMAROLE_APP_BUILD_ID` and `FUMAROLE_LOG_FILE` (host paths), plus what the platform adds below. The cloud sync before and
after is the same as for Wine. `--json` prints the same shape as for Wine with `"os"` the host's,
an empty `prefix`, an empty `token` and an empty `stop_command`: a SIGTERM to the command's process
(steam-host) ends the game.

### macOS (`steam_host_macos.cpp`)

A Mac `libsteam_api.dylib` asks the running Steam over the Mach bootstrap service
`com.valvesoftware.steam.ipctool`, then loads `steamclient.dylib` from the directory of the path
Steam answers. `fumarole steam-host --steam-dir DIR -- GAME [args]` stands in for that Steam:

- It refuses while the name is already registered (Valve's Steam is running, or another fumarole
  game), since the game would then sign in through that one.
- `bootstrap_check_in` registers the name for the host's lifetime, and a thread answers the
  client's 32-byte requests (command at byte 24, `msgh_id` echoed):
  - `100001`, version: echoes the client's version from byte 28 (104 in SDK 1.32's). A zero
    answer makes the client log `ipcserver restart: expected: 104, got: 0` and send kill.
  - `100000`, kill: one way, ignored.
  - `14`, GetSteamPath: Steam's pid (the host's) at byte 28, `<DIR>/steam_osx` at byte 32. The
    client checks the pid with `kill(pid, 0)` and swaps the last component for
    `steamclient.dylib`. Replies stay within 0x220 bytes, the client's buffer less the trailer.

The options are `--steam-dir <macos/>`: `<macos/>` is the directory beside the `fumarole`
executable (`Config::native_binaries_dir`, filled by `bootstrap.py` and
`tools.fumarole_tools.install`). The executable is the launch option's file, or for a `.app` bundle
its `CFBundleExecutable`. The environment adds `DYLD_LIBRARY_PATH=<macos/>`, which an older
libsteam_api with no Steam to ask uses to `dlopen("steamclient.dylib")`:

    {"app_id":357300,"os":"macos","executable":".../Snakebird.app/Contents/MacOS/Snakebird",
     "working_dir":".../Snakebird","prefix":"","log":"...",
     "command":[".../fumarole","steam-host","--steam-dir",".../macos","--",".../Snakebird"],
     "env":{...,"SteamAppId":"357300","DYLD_LIBRARY_PATH":".../macos"},
     "pending_remote_operations":[]}

### Linux (`steam_host_linux.cpp`)

A Linux `libsteam_api.so` (read in Baba Is You's, a 2020s SDK, and Undertale's, SDK 1.3x, with
Ghidra) finds Steam through `$HOME/.steam`: `SteamAPI_IsSteamRunning` reads the pid in
`steam.pid` and checks it with `kill(pid, 0)`; `SteamAPI_Init` loads
`realpath($HOME/.steam/sdk64)/steamclient.so` (`sdk32` in a 32-bit game) and calls
`CreateInterface`. The older SDK fails when no Steam runs; the newer one only warns and loads the
library anyway. A real Steam install owns `~/.steam`, and the game would load Valve's client from
it, so the game gets a home of its own instead:

- The options are `--steam-dir <linux/> --home <data>/linux-home/<appid>`: `<linux/>` is the
  directory beside the `fumarole` executable holding `linux64/steamclient.so` and
  `linux32/steamclient.so` (`launch` refuses without the 64-bit one and warns without the 32-bit
  one).
- steam-host refuses while that home's `steam.pid` names a live process (another launch of the
  app). It makes the private home mirror the user's: every entry of `$HOME` but `.steam` is a link
  to the user's own (links whose target went are removed; files the game made in the private home
  stay), so saves and settings land where they would under Steam. `.steam` there is fumarole's:
  `sdk64` -> `<linux/>/linux64`, `sdk32` -> `<linux/>/linux32`, and `steam.pid` holding
  steam-host's own pid while the game runs, removed after.
- The game runs with `HOME` set to the private home; nothing else in the environment changes, and
  the real `~/.steam` is never read or written.

    {"app_id":736260,"os":"linux","executable":".../Baba Is You/run.sh","working_dir":"...",
     "prefix":"","log":"...",
     "command":[".../fumarole","steam-host","--steam-dir",".../linux","--home",
                ".../fumarole/linux-home/736260","--",".../Baba Is You/run.sh"],
     "env":{...,"SteamAppId":"736260","SteamGameId":"736260","FUMAROLE_LOG_FILE":"..."},
     "token":"","stop_command":[],"pending_remote_operations":[]}

`installed --json` gives each build `"launchable"`: true when `launch` runs that build on this
host (a Windows build anywhere fumarole has Wine's path, and the host's own OS), so a consumer
keys off it rather than off `os`.

A Windows plan also carries `"token"` (the launch's `FUMAROLE_LAUNCH_TOKEN`) and `"stop_command"`
(`[wine, "C:\\fumarole\\fumarole-launch.exe", "--stop", token]`, run with `env`), which ends that
game and nothing else. Every `launch --json` line carries `os` (`windows`, `macos` or `linux`).

## Games side by side in the shared prefix

Plan: `docs/plans/concurrent-games-one-prefix.md`.

- Job per launch (`launcher/launch_job.*`): `fumarole-launch` first asks for the desktop
  (`GetDesktopWindow`), so Wine starts `explorer.exe` from it outside any job, then puts itself in a
  new job object with `KILL_ON_JOB_CLOSE`. Everything it starts (install scripts, the game, the
  game's children) inherits the job; wineserver, services.exe and the services they start never are
  in it (wineboot starts them from the session's first process, before any launcher runs). Whatever
  ends the launcher, a signal included, ends its game when the job's last handle closes. The launcher
  never closes it itself, as that would end it before its exit status, the game's, is set.
- Stop one game: with `FUMAROLE_LAUNCH_TOKEN` set (the host makes one per launch), the launcher
  owns `fumarole-launch-<token>` (a mutex) and `fumarole-stop-<token>` (an event).
  `fumarole-launch.exe --stop <token>` sets the event and waits up to 30 s for the mutex to be
  abandoned; the launcher then hands ActiveProcess on, ends the job's other processes and then
  itself (status 143 from both launchers; Wine's `TerminateJobObject` from inside the job loses a
  64-bit launcher's code). `--stop` exits 0 when the launch ended, 3 when no launch has that token, 1 on a timeout. A
  stop while install scripts run is not seen until they end; the host's fallback below covers it.
- `fumarole launch` on SIGTERM, SIGINT or SIGHUP runs that `--stop`, and if it does not exit 0,
  SIGKILLs its Wine child, whose job then ends the game. It never runs `wineserver -k` and never
  touches other processes of the prefix; it returns 128 + the signal and runs the exit sync.
- ActiveProcess (`launcher/active_process.*`): every launcher writes fumarole's own steamclient
  paths and its pid, under the prefix-wide mutex `fumarole-active-process`. A launcher that ends
  while the key names it hands `pid` to another running `fumarole-launch` (Toolhelp), else 0, so
  a game that calls `SteamAPI_Init` late still finds a live "Steam process". A SteamStub game gets
  its own view instead: the launcher writes `HKCU\Software\fumarole\SteamStubView\<game pid>\
  Software\Valve\Steam\ActiveProcess` (volatile) naming the genuine steamclient, and the injected
  steamclient points the game's `HKEY_CURRENT_USER` at it (`RegOverridePredefKey`) from injection
  until the DRM's first `CreateInterface`, then back, and removes the view
  (`steamclient/drm_shim.*`). The view's `pid` is the running fumarole-launch's. Other games never
  see Valve's path.
- A game whose own launcher starts the SteamStub program (Resident Evil 5's `Launcher.exe`): the
  injected steamclient finds no `.bind` in the launcher and takes its `CreateProcessA`/`W` imports
  instead (`steamclient/child_start.*`). A SteamStub program of the launcher's bitness started
  through them gets its view and the injection before its first instruction. A launcher that finds
  `CreateProcess` through `GetProcAddress`, or starts the game with `ShellExecute`, is not covered;
  the steamclient log warns when there is no such import.
- Prefix session (`launch/prefix_session.*`): `fumarole prefix start <appid> [--os windows]
  [--wine WINE] [--wrapper PROGRAM]` readies the prefix as `launch` does (staging, the update for a
  new Wine build), runs `fumarole-launch.exe --hold-prefix` with the launch environment, and exits
  0 once the holder prints `fumarole prefix ready` (wineboot, services and explorer up), else
  non-zero with the reason; the holder keeps the session alive. A second `prefix start` while one is
  held reports ready and leaves it. `fumarole prefix stop <appid> [same]` runs `wineserver -k` and
  `wineserver -w` and returns once the server is gone. Every Windows game shares the one prefix, so
  the app id is only checked. The log is `<data>/logs/prefix.log`.
- A launch beside the session's start (`launch/session_gate.*`): with `FUMAROLE_PREFIX_GATE=<file>` the caller runs `prefix
  start` at the same time and writes the line `up` or `failed` to that file. The launch signs in and syncs the cloud meanwhile
  and waits for `up` just before it runs Wine. A prefix not settled (`WineLauncher::is_settled`: new, half made, due for an
  update, or with user folders still to join) is waited for before the sign-in, as its files may still move. `failed`, the file
  gone or 6 minutes without a line end the launch, after its exit sync when Steam was told of the start.
- One Wine session spans one X display: every game in the prefix and the holder must run on the
  same display (`docs/issues/one-display-per-prefix.md`). The first launcher or holder of a session
  records its `DISPLAY` in the volatile `HKCU\Software\fumarole\Session` (`launcher/
  session_display.*`); one started on another display while the session lives reports "this
  prefix's Wine session runs on display X" and exits 4 before it touches the desktop.
- With `--wrapper`, every command gets `PROTON_VERB=run`: Proton's default verb waits for the
  prefix's wineserver to exit first, which never happens while another game or the holder runs.

## Check it

`tools/fumarole_tools/wine_run.py <appid> [--no-cloud-upload] [--keep local|cloud] [--host]` runs
`fumarole launch <appid> --json`, starts the command in a headless Gamescope, ends it through its
`stop_command` and runs the post-exit cloud sync; with `--host` Gamescope runs plain `fumarole
launch`, and the run ends it with SIGTERM so the host's stop and post-exit sync show in `wine.log`
(`docs/steamclient.md`, Check it). Neither touches other runs' processes. Separate runs each have
their own Gamescope display, so a run started while another holds the prefix is refused (exit 4,
one display per session). `--alongside APPID ...` runs games side by side on one display: the Gamescope's
primary child holds the session (`--hold-prefix`), the games start `--stagger` seconds apart, the
first is stopped `--stop-first-at` seconds after the last started, and the others must still run at
`--seconds`; `frame_<n>_<appid>.png` after each start and `frame.png` at the end. The game reaches its menu in a prefix that did not exist before, and the log names the launch
option and the staged files.
