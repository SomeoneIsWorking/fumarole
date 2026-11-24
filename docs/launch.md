# Launch (`src/launch/`)

`fumarole launch <appid> [--wine WINE] [--log FILE] [--json] [--no-cloud-upload]
[--keep local|cloud] [-- game arguments]` starts an app that `fumarole install` put on disk. Today
that is a Windows install under Wine with fumarole's Windows steamclient (`docs/steamclient.md`);
native installs are refused.

## Steps

1. The install record (`docs/content.md`) must exist, be complete and be a `windows` install.
2. Sign in and read the app's PICS info. `launch_option.*` picks the entry of `config/launch` that
   Steam starts on the public branch without asking: `config/oslist` and `config/osarch` match the
   install's platform (`content::targets`), no `config/betakey`, not `config/steamdeck` 1, every
   `config/ownsdlc` app owned; then type `default`, `option1`, `option2`, ..., then untyped or
   `none`, first in key order on a tie. The same session signals the launch to Steam Cloud and
   syncs the app's cloud files (`docs/cloud.md`); a failed sync fails the launch, conflicts stop it
   with exit status 3 until `--keep local|cloud` settles them. The session logs off before Wine
   starts.
3. `wine_launch.*`:
   - Wine: `--wine` (a path, or a name looked up on PATH), else `wine` on PATH. Which Wine build
     to use (system, a bundled runner) is the caller's choice; openSU passes it later.
   - Prefix: `<data>/prefixes/<appid>` (`wine_prefix.*`, which also maps the Windows user's
     folders for Auto-Cloud files), one per app. Wine populates it on its first start
     (`WINEDLLOVERRIDES=mshtml=` keeps the Gecko prompt away; Mono stays on, since a .NET game
     cannot load without `mscoree` and the runner ships wine-mono).
   - Staging: `steamclient.dll`, `steamclient64.dll`, `fumarole-launch.exe` and `steam.dll` (a copy
     of the 32-bit steamclient, for Steam2 games: `docs/steamclient.md`) from `windows/`
     beside the `fumarole` executable (`Config::windows_binaries_dir`; the Windows build trees copy
     them there) into the prefix's `C:\fumarole`, replaced by rename only when their bytes differ.
   - Command: `wine C:\fumarole\fumarole-launch.exe <Z: path of the executable> <arguments>`, the
     option's `arguments` split by Windows command-line rules, then the extra arguments.
   - Working directory: the option's `workingdir` under the install, else the executable's
     directory. `fumarole-launch` starts the game in its own working directory, which Wine maps
     from the host's.
   - Environment over the caller's: `WINEPREFIX`, `WINEDLLOVERRIDES`, `FUMAROLE_CONFIG_DIR` (the
     host config dir with the stored account), `FUMAROLE_DATA_DIR` (the host data dir with the
     app's user data and cloud store), `SteamAppId`, `LUCENT_LOG_FILE` (the steamclient's log as a
     `Z:` path; default `<data>/logs/<appid>.log`).
4. Without `--json` Wine runs as a child in that directory with that environment and the host waits
   for it; then it signs in again as the launch's client instance, syncs the cloud (no uploads or
   deletes with `--no-cloud-upload`) and signals the exit sync, also after a crash. `launch` exits
   with Wine's status (128 + signal when killed). With `--json` it prints the plan and exits, so
   openSU runs it with its own runner and then runs `fumarole cloud <appid> --exited`:

       {"app_id":357300,"executable":"...","working_dir":"...","prefix":"...","log":"...",
        "command":["/usr/bin/wine","C:\\fumarole\\fumarole-launch.exe","Z:\\...\\Snakebird.exe"],
        "env":{"WINEPREFIX":"...","WINEDLLOVERRIDES":"mshtml=","FUMAROLE_CONFIG_DIR":"...",
               "FUMAROLE_DATA_DIR":"...","SteamAppId":"357300","LUCENT_LOG_FILE":"Z:\\..."},
        "pending_remote_operations":[]}

## Check it

`tools/fumarole_tools/wine_run.py <appid> [--no-cloud-upload] [--keep local|cloud] [--host]` runs
`fumarole launch <appid> --json`, starts the command in a headless Gamescope and runs the post-exit
cloud sync; with `--host` Gamescope runs plain `fumarole launch`, and the run ends the game with
`wineserver -k` so the host's own post-exit sync shows in `wine.log` (`docs/steamclient.md`, Check
it). The game reaches its menu in a prefix that did not exist before, and the log names the launch
option and the staged files.
