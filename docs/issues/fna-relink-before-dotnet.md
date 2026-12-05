# The FNA overlay's relink can run in a prefix with no .NET

Status: open; goes with the relink. The user does not want game files rewritten, and the runner
is replacing `fna-relink` with a loader run as the game starts (`docs/plans/fna-overlay.md`). That
loader runs after `fumarole-launch` installs the redistributables, so this order problem ends
with the relink step.

Found 2026-12-05 by reading the order in `WineLauncher::prepare`, then confirmed by dxmt-mac
(Mac, runner GE-Proton11-12-macos-3, which carries no Wine Mono). The overlay is built in
`prepare`, before the game starts. A game's .NET redistributable installs later, in
`fumarole-launch` at game start. So on an XNA game's first launch in a prefix with no .NET
Framework yet, `fna-relink.exe` (a .NET Framework 4.0 program) starts with no runtime, and Wine's
`mscoree` opens its "install Wine Mono" dialog on the desktop and blocks the launch.

Expected: the first launch installs the game's redistributables, then relinks, then starts the
game, with no dialog. dxmt-mac suggests relinking after the redistributables and failing with a
message if the prefix still has no .NET.
