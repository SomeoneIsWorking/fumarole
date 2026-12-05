# The .NET 3.5 SP1 redistributable spends minutes retrying language pack downloads

Status: fixed 2026-12-05 for games that do not use .NET. A game whose executable has no CLR
runtime header skips its .NET scripts (`docs/launch.md`). On Fedora (GE-Proton11-16) Snakebird
from a new prefix logged `3.5 SP1 skipped; the game is not a .NET program` and its frame showed
the title menu. Dust from a new prefix still ran its .NET 4.0 entry (that run was stopped for low
memory during the installer). The installer's own slowness and the 1603 remain for a real .NET
3.5 game, if one turns up.

Found 2026-12-05 on Fedora (system Wine 11.22 Staging) while checking two Snakebird (357300) builds side by
side. On the first launch in a prefix, Snakebird's `_CommonRedist\DotNet\3.5` script runs
`dotnetfx35.exe /q /norestart`. The game shows nothing for more than 6 minutes. The installer's
`%TEMP%\dd_dotnetfx35error.txt` logs one failed BITS download about every 30 s
(`Microsoft .NET Framework 3.5LP(x64) - HEB: ... BG_JOB_STATE_ERROR`, error -2145844844), one
for each language pack, before it gets to `netfx20a_x64.msi`. The real shared prefix has no
`CommonRedist\.NET\3.5` key either, so its next Snakebird launch would run this too.

A third run in that prefix, after two runs were stopped mid-install, ended after 5 minutes with
`SETUP EXIT CODE - 1603` (`dd_dotnetfx35install.txt`), and the launcher did not start the game.
Whether a single uninterrupted run in a fresh prefix also fails has not been checked yet.

Expected: the redistributable step finishes in about the time the installer takes offline, without
a download attempt per language.

## What the user said (2026-12-05, Fedora session)

"Can't we substitute .NET?", then "We replaced Mono with .NET so XNA will work but now we replaced
XNA with FNA so who knows", then on whether to build it: "I'm not sure, figure it out please".

Snakebird does not use .NET: it is a Unity game with its own Mono (`Snakebird_Data/Mono`), and
`Snakebird.exe` is a native PE that imports no `mscoree`. Steam lists the .NET 3.5 installer for it
anyway. Dust still needs Microsoft's runtime whichever library serves XNA: its `SteamWrapped.dll`
patches JIT-compiled code, which only works on Microsoft's CLR (`dust-needs-xna-redist.md`).

Fix to build: a game whose executable is not a .NET program skips its .NET scripts, and wine-mono
or whatever runtime the prefix holds stands in, as with Proton. A .NET game keeps running them.
