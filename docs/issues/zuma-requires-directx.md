# Zuma Deluxe stops on "This application requires DirectX to run"

Status: fixed.

Found 2026-12-01 on Fedora with openSU's `tools.game_run steam:3330` (Zuma Deluxe, Windows
build, launched by `fumarole launch` under GE-Proton in the shared prefix): the game's window is a
message box, "This application requires DirectX to run. You can get DirectX at
http://www.microsoft.com/directx", and no menu follows. The launch itself is clean (steamclient
staged, Wine running, a window shown).

## Cause and fix

Fixed 2026-12-01. `dxgi.dll` and `ddraw.dll` import `wined3d.dll`, which in a Proton build imports
`libvkd3d-*.dll` from `<runner>/lib/vkd3d`. Proton's launcher script puts that directory on
`WINEDLLPATH`; `fumarole launch` ran `wine` bare, so the prefix update never installed those DLLs
into `system32`, wined3d failed to load and the game saw no DirectX (Tacklebox, a Unity game,
exited with 53 for the same reason). `WineLauncher::prepare` now sets the path (`docs/launch.md`).
A prefix already updated without it is repaired once with
`WINEPREFIX=<prefix> WINEDLLPATH=<runner>/lib/vkd3d <runner>/bin/wine wineboot -u`, or by the next
runner change. Proven with `tools.game_run steam:3330`: the menu ("Click here to play!") shows.
