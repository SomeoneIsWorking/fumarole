# A Wine prefix update stops behind a .NET dialog once Microsoft's .NET is installed

Status: fixed 2026-12-05. Cause: Wine's update runs `wine.inf`'s `11,,mscoree.dll,1`, which
calls `DllRegisterServer` in the prefix's `mscoree.dll`; with Microsoft's there (`mscoree=native`)
its shim raises the dialog in `rundll32`. When the prefix holds Microsoft's `mscoree` and the
runner will update it, `WineLauncher::prepare` now runs the update itself with `mscoree=` and
waits for that Wine session to end (`docs/launch.md`). On Fedora, switching the shared prefix
from GE-Proton11-16 to system Wine 11.22 and back logged `updating for <wine> with mscoree off`
each time, and both runs' frames showed Dust's title. Confirmed on the Mac by dxmt-mac at a95d1fe: after
installing runner GE-Proton11-12-macos-3 (a new wine.inf), launching 236090 logged the update, no
.NET dialog appeared, no rundll32 was left, and Dust started.

Dead end: putting `mscoree=` in the launcher's `WINEDLLOVERRIDES` and having fumarole-launch set
the game's overrides back. Wine's session services (`mscorsvw`) kept `mscoree` off, and DustAET.exe
still failed with `mscoree.dll not found`.

Reported 2026-12-05 by dxmt-mac (Mac, fumarole 82e5edc, runner GE-Proton11-12-macos-2, a new Wine
build), `fumarole launch 2985610 --wine <runner>/bin/wine` from Painted Wall: the first launch
after the runner changed stopped behind a ".NET Framework Initialization Error" dialog. Wine
updated the prefix for the new build and ran `rundll32.exe setupapi,InstallHinfSection
DefaultInstall 128 <runner>/share/wine/wine.inf`, then the same from syswow64 with
`Wow64Install`. Both load the prefix's `mscoree.dll`, Microsoft's from the .NET 4.0
redistributable, and each raised the dialog. The launch waited there until the dialog was
dismissed. Ending both `rundll32` processes let the update finish and the game start.

Reproduced 2026-12-05 on Fedora, shared prefix with Microsoft .NET 4.0 (from Dust): a launch with
system Wine 11.22, then one with GE-Proton11-16, each updated the prefix, and each run's frame
was a dialog "Unable to find a version of the runtime to run this application". The launcher
printed nothing, so Dust never started. The next GE-Proton11-16 launch, with the prefix already
updated, reached Dust's title.

Expected: a runner change updates the prefix without a dialog, and the game starts.
