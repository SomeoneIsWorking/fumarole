# Under a Proton runner the game gets Proton's steamclient, not fumarole's

Status: fixed (2026-12-04).

Found 2026-12-04 on Fedora with `wine_run 357300 --wine <GE-Proton11-16>/files/bin/wine` (and Dust,
236090, the same way): Snakebird shows its menu, but fumarole's steamclient writes no log. With
`WINEDEBUG=+loaddll,warn+module`:

    warn:module:find_builtin_dll cannot find builtin library for L"\\??\\C:\\fumarole\\steamclient.dll"
    trace:loaddll:build_module Loaded L"C:\\windows\\system32\\lsteamclient.dll" at 78960000: builtin
    trace:loaddll:build_module Loaded L"C:\\fumarole\\steamclient.dll" at 78C20000: native
    trace:loaddll:free_modref Unloaded module L"C:\\fumarole\\steamclient.dll" : native

Proton's loader answers a load of any `steamclient.dll` with its own `lsteamclient.dll` (its bridge
to a running Steam client). With no Steam running, `SteamAPI_Init` fails and games that go on
without Steam (Snakebird) hide it. The system Wine loads fumarole's DLL normally.

Expected: `steam_api` takes the DLL path from `ActiveProcess\SteamClientDll`, so a staged name
other than `steamclient.dll` reaches fumarole's DLL under any runner.

## Fix

The DLLs are staged as `fumarole-steamclient.dll` and `fumarole-steamclient64.dll`
(`src/launch/launcher_contract.h`, read by both `wine_launch.cpp` and the launcher). Snakebird under
GE-Proton11-16 then logs its `SteamClient017` interfaces from fumarole's steamclient.
