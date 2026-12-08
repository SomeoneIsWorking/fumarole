# An app that names no system is listed with none and installed as the host's build

Status: fixed 2026-12-08: `account::app_oslist` gives an app's systems (its `common/oslist`, else
those its depots name, else Windows, as Steam takes such an app); `list` prints them and `install`
without `--os` takes the host's build only where the app ships one, else Windows. On Fedora, `list`
now gives Zuma's Revenge (3620) `["windows"]`, and no owned app (406) is left with none.

Found 2026-12-08 on the MacBook Air through Painted Wall (mac-rc): Install on Zuma's Revenge said
"Steam is not running", because `fumarole list --json` gave it `"os": []` and Painted Wall did not
take it as a fumarole game. `fumarole install 3620` run by hand installed "the macOS build": depot
3621, which names no OS and holds the Windows game (`ZumasRevenge.exe`), recorded as `macos`.

Cause: `Licences::describe` read only `common/oslist`, which older apps lack; and
`Installer::install` defaulted to the host's OS, which a depot without an oslist always matches.
