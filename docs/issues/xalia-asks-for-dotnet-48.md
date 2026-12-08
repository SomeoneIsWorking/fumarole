# Proton's Xalia asks for .NET Framework 4.8 in the shared prefix

Status: fixed 2026-12-08.

The player, 2026-12-08 (MacBook Air guest, Painted Wall hosting on Fedora), a screenshot of
Roboquest's stream showing a Windows dialog: "To run this application, you first must install one of
the following versions of the .NET Framework: .NETFramework,Version=v4.8 / Would you like to download
and install .NETFramework,Version=v4.8 now?"

The asking program is GE-Proton's `xalia.exe` (`files/share/xalia`), which Proton's launcher starts
for every game (`PROTON_USE_XALIA=1` unless the app's compat config says `noxalia`). It is a
.NET Framework 4.8 program. fumarole's shared prefix has Microsoft's `mscoree` with .NET 4.0 in place
of wine-mono (`docs/plans/shared-redistributables.md`), so the .NET shim asks to download 4.8.

Since 2026-12-08 `WineLauncher::prepare` sets `PROTON_USE_XALIA=0` when the prefix holds Microsoft's
`mscoree`. Launched from Painted Wall on Fedora, Roboquest then runs with no `xalia.exe` among the
prefix's processes and no dialog.
