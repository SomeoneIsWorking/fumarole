# Zuma Deluxe stops on "This application requires DirectX to run"

Status: open.

Found 2026-12-01 on Fedora with openSU's `tools.game_run steam:3330` (Zuma Deluxe, Windows
build, launched by `fumarole launch` under GE-Proton in the shared prefix): the game's window is a
message box, "This application requires DirectX to run. You can get DirectX at
http://www.microsoft.com/directx", and no menu follows. The launch itself is clean (steamclient
staged, Wine running, a window shown).
