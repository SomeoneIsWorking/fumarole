# SteamStub refuses Devil May Cry 5 with "Application load error 3:0000065432"

Status: open.

Fedora 2026-12-16, wine-staging 11.23, `wine_run 601150 --seconds 150 --no-cloud-upload --keep
local --dll-overrides dinput8=b` (REFramework in the game folder left out; the folder is not
changed). Asked for by the `fedora` session for the user. With `SteamClient014` served, the
steamclient signs in and answers the user stats, and the frame is SteamStub's error box
"Application load error 3:0000065432". Expected: DMC5's title screen.

What the DRM did, from one `+reg,+loaddll` run and one `warn+module` run:
- It reads `HKCU\Software\Valve\Steam\ActiveProcess` (`SteamClientDll`, `SteamClientDll64`) and
  loads `C:\fumarole\fumarole-steamclient64.dll`; it reads no other Steam key.
- It asks for `SteamClient017` and `SteamClient014` and no other interface (each first request is
  logged), and looks up no steamclient export fumarole lacks.
- No `not served:` gap is logged, so it called only served `ISteamClient` slots that fetch no
  interface (pipes, the global user, hooks).

So the refusal comes from something the logs do not show. Next: decompile the decrypted SteamStub
payload to read its checks, rather than another run per guess.

With REFramework loaded, the game instead crashes inside Wine's `d3d12.dll`, called from the
REFramework plugin `reframework/plugins/sssiyan.dll` while it hooks Direct3D 12 (its own
`re2_framework_log.txt`).
