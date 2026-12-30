# Code map

| Module | Owns |
|---|---|
| `src/config/` | `Config`: the one reader of the environment (config, data and scratch dirs, launched app id, PATH, the caller's DLL overrides, the Windows binaries' folder). |
| `src/platform/wine.*` | Windows builds: a host path mapped onto Wine's drives (`wine_get_dos_file_name`). |
| `src/platform/program.*`, `program_posix.cpp`, `program_android.cpp` | The one exec of a program in a forked child, its arguments and environment laid out before the fork; on Android through the system's linker for a file the app may not execute. |
| `src/platform/diagnostics*` | Log lines on stderr on every system (Lucent's default on Android is logcat). |
| `src/kv/` | Valve KeyValues tree; text (VDF) and binary parsers; numbers in it. |
| `src/crypto/symmetric.*` | Steam's symmetric decryption (ECB-wrapped IV, AES-256-CBC/PKCS7): saved login token, manifest names, depot chunks. |
| `src/net/http_client.*` | Plain HTTP(S) GET over one reusable libcurl handle (CM directory, content servers). |
| `src/net/gunzip.*` | Inflates gzip or bare deflate data of a declared size. |
| `src/net/tls_roots*` | The system's root certificates for a curl handle, where libcurl's built-in place is not theirs (Android). |
| `src/cm/web_socket.*` | WebSocket transport over libcurl, whole binary messages. |
| `src/cm/directory.*` | CM server list from `ISteamDirectory/GetCMListForConnect`. |
| `src/cm/client.*` | CM connection: protobuf framing, `CMsgMulti`, jobs, service calls, heartbeat. See `docs/cm.md`. |
| `src/cm/reader_thread.*` | Starts the connection's reader with every signal blocked. |
| `src/cm/emsg.h` | EMsg ids and protocol constants. |
| `src/account/token_store.*` | Stored account name, steam id and refresh token (0600 file), and when Steam first refused them; the account as `auth --export`'s JSON line and back. |
| `src/account/qr_image.*` | QR code PNG writer. |
| `src/account/qr_sign_in.*` | IAuthentication QR sign-in flow. See `docs/account.md`. |
| `src/account/steam_login.*` | Reuses the desktop Steam client's saved login (loginusers.vdf most-recent account, local.vdf ConnectCache token). See `docs/account.md`. |
| `src/account/session.*` | Refresh-token logon, licence list, the free licence of a free app and game connect tokens. |
| `src/account/logon_refusal.*` | The refusals: `LogonRefused` with its EResult, `SignInsRefused` (wait), `SignInEnded` (sign in again). |
| `src/account/refresh_token.*` | A refresh token's own expiry, from its `exp` claim. |
| `src/account/stored_sign_in.*` | The stored sign-in for a logon: none, run out, accepted, or refused for now or for too long. `tests/logon_refusal_test.cpp` checks it. |
| `src/account/web_login.*` | The account's Steam web login (`steamLoginSecure`) from its refresh token, for `fumarole web-session`. See `docs/account.md`. |
| `src/account/pics_answer.*` | What a PICS answer holds: package infos, and an error when it leaves out what was asked. |
| `src/account/product_info.*` | PICS product info: app and package KeyValues, app access tokens. |
| `src/account/app_info_store.*` | App info texts by checksum: kept in `<data>/appinfo`, else from Steam's web host. |
| `src/account/licences.*` | Licences to owned app and depot ids (package info); app names; the systems an app ships for (`app_oslist`: its `common/oslist`, else its depots', else Windows). |
| `src/account/tickets.*` | App ownership and encrypted app ticket requests, the ownership ticket layout and validity checks. |
| `src/account/auth_tickets.*` | Auth session tickets: game connect token + session header + ownership ticket, registered by `ClientAuthList`. |
| `src/fs/relative_path.*` | A Steam-given file name (`\` or `/` separated) as a safe relative path: manifest entries, cloud files. |
| `src/crypto/sha1.*` | SHA-1 of bytes and files. |
| `src/crypto/hex.*` | Lower-case hex of digests. |
| `src/account/personas.*` | Other users' personas (name, picture, state, game played, rich presence, last seen): `ClientRequestFriendData` asked, `ClientPersonaState` kept, EPersonaChange flags of each change. |
| `src/account/friends.*` | The account's friends list from `ClientFriendsList` (full and incremental), each individual with its EFriendRelationship; asks the friends' personas. |
| `src/account/game_join.*` | The app a user plays and the command line that joins them, from their persona. |
| `src/account/messages.*` | Messages with friends over Steam's `FriendMessages` service. |
| `src/account/dlc.*` | An app's DLC from PICS `extended/listofdlc`: names, release state, ownership. |
| `src/stats/user_stats.*` | The account's stats and achievements for an app: schema, values, store. See `docs/stats.md`. |
| `src/stats/stats_files.*` | An app's schema and values kept under the data dir as Steam's client keeps them. |
| `src/stats/leaderboards.*` | An app's leaderboards on Steam's leaderboard service: find or create, entries, scores, UGC. See `docs/stats.md`. |
| `src/workshop/published_files.*` | Steam's `PublishedFile` service: subscriptions, search, details, votes. See `docs/workshop.md`. |
| `src/workshop/item_store.*` | An app's subscribed Workshop items as recorded on this device, their states and places. |
| `src/workshop/uploaded_file.*` | The bytes of a file uploaded to Steam, from its web address. |
| `src/workshop/item_sync.*` | An app's Workshop folder brought to its subscriptions: downloads, updates, removals. |
| `src/userdata/app_user_data.h` | Per-app user data layout under the data dir: `local`, `remote` (ISteamRemoteStorage files), `cloud.vdf`, `backups`, `launch.vdf`. |
| `src/cloud/cloud_service.*` | Steam Cloud calls: changelist, download, upload batch, launch/exit signals, conflict resolution. See `docs/cloud.md`. |
| `src/cloud/cloud_sync.*` | Two-way sync by Steam's change-number rule with the sync record; conflicts and `Keep`. |
| `src/cloud/cloud_backup.*` | Dated backups of cloud and local copies before they are replaced or deleted; whole-cloud backup. |
| `src/cloud/cloud_paths.*` | Cloud path to local file (store or Auto-Cloud root folder) and the local files that belong to the cloud. |
| `src/cloud/save_locations.*` | App info `ufs/savefiles` Auto-Cloud rules; ERemoteStoragePlatform bits. |
| `src/cloud/cloud_file_io.*` | Cloud file writes with the cloud timestamp; file mtime as Unix seconds. |
| `src/cloud/launch_record.*` | The client instance that signalled a launch, kept for the exit sync. |
| `src/cloud/local_store.*` | The ISteamRemoteStorage files of the local store, local writes only. |
| `src/fs/atomic_file.*` | Whole-file replace through a synced temp file and rename (POSIX and Windows). |
| `src/content/platform.*` | `Platform` (oslist, osarch, language), the host OS, whether an oslist names an OS, and whether an app info entry's `config` targets a platform. |
| `src/content/depots.*` | Depot choice from PICS app info for an OS/arch/language and the account's licences. See `docs/content.md`. |
| `src/content/content_service.*` | CM side of downloads: depot keys, manifest request codes, content server list. |
| `src/content/cdn.*` | Content server pool and per-thread HTTP fetch of manifests and chunks with failover. |
| `src/content/manifest.*` | Depot manifest sections, name decryption, clear-name serialization, safe relative paths. |
| `src/content/chunk.*` | Chunk decrypt, VZip/VZstd/PKZip decompress, Adler-32 check. |
| `src/content/depot_download.*` | One depot into a directory: plan (keep good chunks), parallel fetch and write, file flags. |
| `src/content/install_store.*` | Install records, one per app and OS, the preferred build, and saved manifests under the data directory. |
| `src/fs/random_access_file.*` | A file written at offsets from several threads (POSIX and Windows). |
| `src/fs/file_lock.*` | An exclusive lock on a file, held while the object lives. |
| `src/fs/read_file.*` | A whole file's bytes. |
| `src/content/manifest_fetch.*` | A depot's manifest from the content servers, by its gid. |
| `src/content/installs.*` | The machine's installs: fumarole's records joined with Steam's manifests; what Steam's manifest of a build needs from app info. |
| `src/content/install_removal.*` | `uninstall`: one build's files, Steam's manifest of it and its record. |
| `src/content/install_move.*` | `move`: an install into another Steam library, resumable. |
| `src/content/install_progress.h` | The progress an install or a move reports. |
| `src/content/steam_installs.*` | Steam's `appmanifest_<appid>.acf`: read as an install or a record, and composed for a build. |
| `src/content/steam_libraries.*` | The desktop Steam client's libraries: the default one, which build Steam keeps, where a build goes, and its manifests written and removed. See `docs/content.md`. |
| `src/content/steam_client.*` | Whether the desktop Steam client runs. |
| `src/fs/folder_copy.*` | A folder copied file by file, synced and compared, and the old one removed (POSIX). |
| `src/content/installer.*` | `install`: licences, app info, the build when no `--os` is given (the recorded one, else the host's where the app ships it, else Windows), depots, keys, manifests, downloads, record; the app's shared depots into their own app's folder. |
| `src/content/verifier.*` | `verify`: sizes and SHA-1 against the saved manifests. |
| `src/steamclient/` | Windows `steamclient(64).dll` for games under Wine, and the macOS `steamclient.dylib` and Linux `steamclient.so` for native builds (`linux_exports.map`: the .so's exports). See `docs/steamclient.md`. |
| `src/steamclient/exports.cpp` | DLL boundary: `CreateInterface`, `Steam_BGetCallback`, `Steam_FreeLastCallback`, `Steam_GetAPICallResult`; Steam2's `SteamStartup`, `SteamSetUser`, `SteamIsAppSubscribed`, `SteamBlockingCall`, `SteamCleanup` for the copy staged as `steam.dll`. |
| `src/steamclient/drm_shim.*` | SteamStub shell inside the game: the genuine steamclient loaded and its `CreateInterface` redirected to fumarole; the game's HKCU on its ActiveProcess view until the DRM calls in. In a program without SteamStub it hands over to `child_start`. |
| `src/steamclient/child_start.*` | A game's own launcher: its `CreateProcess` imports, so the SteamStub game it starts is readied as fumarole-launch readies one. |
| `src/steamclient/client.*` | `Client`: interface objects by version, pipes, the global user, the game server user and its callbacks, shutdown. |
| `src/steamclient/connection.*` | The game's signed-in session on a worker thread: licences, tickets, auth ticket handles, friends and personas (posting `PersonaStateChange_t`). |
| `src/steamclient/callbacks.*` | Callback queue and API call results. |
| `src/steamclient/interface_spec.h`, `interface_specs.h`, `app_ticket_spec.h`, `legacy_sdk_specs.h` | Slot tables per interface version (`interface_specs.h` generated by `flat_api.py`, `legacy_sdk_specs.h` by `adapter_specs.py` from Valve's steamclient.dll; ISteamAppTicket by hand). |
| `src/probe/friends_probe.cpp` | `friends_probe.exe`: loads a game's `steam_api` and writes the friends list it sees through the flat API. |
| `src/probe/old_client_probe.cpp` | `old_client_probe.exe`: calls all 24 `SteamClient010` slots of a steamclient by number, as a 2010 `steam_api` does, without signing in. |
| `src/steamclient/vtable_check.cpp` | `steamclient_vtable_check`: builds every served version's vtable and reports stack-shape mismatches. |
| `src/steamclient/out_size_check.cpp` | `steamclient_out_size_check`: calls `GetQuota` on every version and reports writes past the room a game has. |
| `src/steamclient/vtable.*` | Vtable building: served methods by name with ABI-shape checks, generated stubs for the rest. |
| `src/steamclient/gap_log.*` | Unserved methods a game called, logged and counted. |
| `src/steamclient/served.*`, `*_methods.cpp` | Served methods per family: client, user, apps, utils, friends, game server, app ticket, user stats and its leaderboards, remote storage and its published files, UGC, networking, input, inventory. |
| `src/steamclient/worker_call.h` | An API call run on the connection's worker with its result, for families whose calls ask Steam. |
| `src/steamclient/workshop_items.*` | The running app's subscribed Workshop items, their downloads, and uploaded files a game downloads. |
| `src/steamclient/workshop_queries.*` | ISteamUGC query handles: what each asks and Steam's answer. |
| `src/steamclient/published_file_text.h` | A published file's texts cut to the fixed arrays of Steamworks structs. |
| `src/steamclient/remote_storage_state.*` | ISteamRemoteStorage state between calls: async reads, write streams. |
| `src/steamclient/networking_identity.*` | A `SteamNetworkingIdentity` in its string form, for binding auth tickets. |
| `src/steamclient/steam_types.h` | Steamworks ABI types, callback ids and payloads. |
| `src/launch/steamstub_shell.*` | Which games need the signed steamclient shell (a SteamStub program, or a launcher beside one of its bitness), and where appid 1007's genuine steamclient is installed. |
| `src/launch/launch_option.*` | The launch option Steam picks from PICS `config/launch` for a platform. See `docs/launch.md`. |
| `src/launch/wine_launch.*` | `launch` under Wine: staged Windows binaries, environment, command; run and wait, or JSON plan. |
| `src/launch/wine_desktop.*` | `--desktop`: a launch's command inside a Wine virtual desktop. |
| `src/launch/dll_overrides.*` | `WINEDLLOVERRIDES` added to what is there. |
| `src/launch/native_launch.*` | `launch` for an install of the host's own OS (macOS, Linux): the `steam-host` command and environment; which builds launch here (`launches_here`). |
| `src/launch/steam_host.*`, `steam_host_macos.cpp`, `steam_host_linux.cpp`, `steam_host_android.cpp` (refuses) | `fumarole steam-host`: the stand-in Steam a native game's libsteam_api finds (macOS: the `ipctool` Mach service, `.app` bundle executable; Linux: the game's private home with fumarole's `.steam`, `steam.pid`), the game run as a child. |
| `src/launch/process_group.*` | A child started in its own process group or working directory, and waited for with stop signals passed on. |
| `src/launch/prefix_session.*` | `prefix start\|stop`: the shared prefix's Wine session brought up and held (`--hold-prefix`), and ended (`wineserver -k`). |
| `src/launch/session_gate.*` | A launch's wait for a prefix session its caller starts beside it (`FUMAROLE_PREFIX_GATE`). |
| `src/launch/stop_catcher.*` | The stop signals a launcher catches while a game runs and passes on. |
| `src/content/redistributables.*` | The `installscript.vdf` files of an app's installed shared depots, the game's own scripts (the files its manifests flag `0x100`), and the shared depots it lists that are not installed. See `docs/content.md`. |
| `src/launch/launcher_contract.h` | What the host and `fumarole-launch.exe` agree on: staged binary names, the install scripts variable. |
| `src/launch/wine_prefix.*` | The shared Wine prefix, its Windows user folders (Auto-Cloud roots), folding in the old per-app prefixes, its own copies of linked system files, whether it holds Microsoft's mscoree and whether a Wine build will update it. |
| Lucent's `wine_prefix` (`~/repo/lucent`) | The user's folder under both names, a prefix per processor, the games' HKCU keys carried between them, files merged with the newer staying, a path as Windows spells it, a build's own system files. openSU uses it for its own prefixes. |
| `src/launch/prefix_update.*` | A prefix set up for a new Wine build in a session of its own, with mscoree off when it is Microsoft's or the build has no Mono; whether one was left half made, and completing it. |
| `src/launch/wine_build.*` | Whether a Wine build finds the Mono it wants. |
| `src/launch/wine_file_marker.*` | Whether a PE file is Wine's own (builtin or placeholder); shared by the host and fumarole-launch. |
| `src/launcher/main.cpp` | `fumarole-launch.exe`: runs the install scripts, writes the `ActiveProcess` key, puts its directory first on `PATH` (for `steam.dll`), runs the game in its working directory, waits for it or its stop; `--stop <token>`; `--hold-prefix`. |
| `src/launcher/launch_job.*` | One launch's job object (`KILL_ON_JOB_CLOSE`), its stop event and lifetime mutex by token, `--stop`. |
| `src/launcher/session_display.*` | The display the prefix's Wine session runs on; refuses a launcher or holder on another display. |
| `src/launcher/active_process.*` | The prefix's `ActiveProcess` key: fumarole's paths, the live `pid` handed between launchers, a SteamStub game's per-pid view. |
| `src/launcher/process_inject.*` | Loading a DLL into the suspended game (`CreateRemoteThread(LoadLibraryW)`), for the SteamStub shell. |
| `src/launcher/steamstub_start.*` | Readying a suspended SteamStub program: its ActiveProcess view and fumarole's steamclient, shared by the launcher and the steamclient in a game's own launcher. |
| `src/launcher/owned_handle.h` | A Windows kernel handle closed when it goes. |
| `src/launch/steam_only.*` | Which files of a game Steam makes (Custom Executable Generation). |
| `src/launch/made_programs.*`, `program_not_made.h` | The programs Steam made for the shared prefix: kept, found, still fitting or not; the folder the game starts from. See `docs/launch.md`, Programs Steam makes. |
| `src/launch/valve_client.*` | Valve's own client files that make them: the pinned version, fetched and checked. |
| `src/launch/program_maker.*`, `program_maker_contract.h` | Runs `fumarole-make-program.exe` in the prefix with a Steam folder laid out for one game; what the two agree on. |
| `src/launch/piped_child.*` | A child given its input over a pipe, read line by line, with a deadline. |
| `src/program_maker/` | `fumarole-make-program.exe`: `valve_library.*` drives Valve's `steamclient.dll`, `steam_folder_keys.*` the registry's word on where Steam is, `main.cpp` the sign-in and the request. |
| `src/launcher/steam_folder.*` | Has the registry name Steam's folder in the prefix, which programs Steam made check. |
| `src/launcher/start_channel.*`, `start_channel_contract.h`, `start_channel_check.cpp` | The Steam client's side of the start check in games with Custom Executable Generation, and its named objects; `start_channel_check.exe` asks it as a game does. See `docs/launch.md`. |
| `src/launcher/registry_string.*` | Reading and writing a registry text value for the launcher. |
| `src/launcher/script_file.*` | What reading an `installscript.vdf` takes: the host's list of scripts, a script's text, registry key names. |
| `src/launcher/script_registry.*`, `script_registry_check.cpp` | The registry values a game's own install scripts name; `script_registry_check.exe <empty folder>` applies a made-up script and reads them back. See `docs/launch.md`. |
| `src/launcher/install_scripts.*` | Steam's `installscript.vdf` `Run Process` entries, run once per `hasrunkey`. See `docs/launch.md`. |
| `src/launch/pe_image.*` | What a PE file says of itself: .NET program (CLR runtime header), SteamStub, 64-bit, a raw data resource; shared by the host and fumarole-launch. |
| `src/launch/child_process.*` | Running a host program with extra environment and waiting for its exit status. |
| `src/launch/fna_route.*` | XNA games on the runner's FNA: whether a game takes the route, the loader it starts through and its environment. |
| `src/launch/popcap_wrapper.*` | Whether a game's PopCap Steam wrapper needs `-changedir` given to it (`properties/partner.xml` `VistaCompliant`), and what its game needs set in the prefix, from the game's own files. See `docs/launch.md`. |
| `src/launcher/popcap_prefix.*` | Sets a PopCap game's registry link, DPI layer and reported GPU in the prefix before it starts. |
| `src/launcher/registry_link.*` | Makes one registry key a link to another, merging what it held. |
| `src/launcher/popcap_prefix_check.cpp` | `popcap_prefix_check.exe <empty folder>`: checks the two above in a new prefix. |
| `src/launcher/installer_status.h` | Which exit codes of a redistributable's installer mean it is installed. |
| `src/launcher/dotnet_on_wine.*` | A Wine prefix readied for Microsoft's .NET Framework installer: wine-mono removed, native `mscoree`, Windows XP while it runs. |
| `src/launcher/msi_registration.*` | A Windows Installer product's cached package, and removing an orphaned product's registration. |
| `src/launcher/windows_host.*` | Whether the launcher runs under Wine and on 64-bit Windows. |
| `src/launcher/report.*` | The launcher's messages on stderr, with `GetLastError` where it applies. |
| `src/cli/app_cloud.*` | One app's cloud for the CLI: paths composed from config, prefix and install; launch/exit signals and sync. |
| `src/cli/main.cpp` | `fumarole` CLI entry point: usage and the dispatch of each command to its owner below; nothing else. |
| `src/cli/arguments.*` | Argument words every command shares: app id, build OS. |
| `src/cli/account_commands.*` | `auth` (`--from-steam`, `--qr`, `--export`, `--import`, `--status`), `web-session`, `ticket`, `stats`. |
| `src/cli/cloud_command.*` | `cloud`: arguments, sync or backup, the conflict exit status. |
| `src/cli/install_commands.*` | `installed`, `install`, `update`, `verify`, `repair`, `move`, `uninstall`, `libraries`. |
| `src/cli/installs_here.*` | This machine's `Installs` from the config, and one install with the facts and manifests a command needs. |
| `src/cli/library_command.*` | `list`, `updates`, and `library`, both in one logon. |
| `src/cli/friends_command.*` | `friends session`: friends, their changes and messages as JSON lines. See `docs/friends.md`. |
| `src/cli/session_input.*` | A session's commands from stdin, read on a thread, and its output lines. |
| `src/cli/workshop_command.*` | `workshop`: its commands, their JSON, and the session that answers many on one sign-in. |
| `src/cli/steam_made_game.*` | `launch` of a game whose program Steam makes: consent, fetching, making, progress lines. |
| `src/cli/launch_command.*` | `launch`: arguments, sign-in and cloud around the game, the SteamStub provision, `--json` plan. |
| `src/cli/launch_session.*` | The one session of a `launch`, before the game and for the exit sync; a new logon when it no longer answers. |
| `src/cli/prefix_command.*` | `prefix start\|stop`. |
| `cmake/SteamProtobufs.cmake` | Pinned download of SteamDatabase/Protobufs and protoc generation. |
| `tools/fumarole_tools/deps.py` | Pinned third-party builds per toolchain (host: abseil, protobuf, xz, zstd, mbedTLS; Windows, macOS and Linux steamclients: those, zlib and curl, Linux's in the podman image) into the shared prefix. |
| `cmake/toolchains/windows-llvm-mingw.cmake` | llvm-mingw cross toolchain for the Windows trees. |
| `cmake/toolchains/linux-i386-clang.cmake`, `tools/containers/linux-steamclient/Containerfile` | The Linux steamclient's build image and its 32-bit toolchain. |
| `tools/fumarole_tools/package.py` | The package other programs carry: a `fumarole` with its libraries inside (`FUMAROLE_STANDALONE`), its steamclients and the licences, as a `.tar.xz` with its checksum; `--android` for openSU's app ([plan](plans/android.md)). |
| `tools/fumarole_tools/flat_api.py` | Generates `interface_specs.h` from a Ghidra decompile of a game's `steam_api.dll`. |
| `tools/fumarole_tools/adapter_specs.py`, `tools/fumarole_tools/ghidra/AdapterVtables.java` | Generates `legacy_sdk_specs.h` from a Ghidra dump of the adapter vtables in Valve's `steamclient.dll`. |
| `tools/fumarole_tools/interface_scan.py` | Lists the interface versions installed Windows games ask for that the built steamclient does not serve. |
| `tools/fumarole_tools/workshop_probe.py` | Maintainer check: asks for an app's Workshop items through a Linux `libsteam_api.so` under `steam-host` and prints the answers. |
| `tools/fumarole_tools/friends_probe.py` | Maintainer check: runs `friends_probe.exe` in an installed game's place under `fumarole-launch` and prints the friends it saw. |
| `tools/fumarole_tools/wine_run.py` | Maintainer check: `fumarole launch --json` run in headless Gamescope, one PipeWire frame, stopped through its own `--stop` (a native build's steam-host by SIGTERM); `--alongside` games side by side on one display. |
| `bootstrap.py`, `run.sh` | Fresh-clone setup: provision, configure, build the host CLI, both Windows trees (which copy their binaries into `build/agent/src/windows`) and the host OS's native steamclient (`macos/`, or `linux/linux64` and `linux32`). |
