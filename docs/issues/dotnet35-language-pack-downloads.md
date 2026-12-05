# The .NET 3.5 SP1 redistributable spends minutes retrying language pack downloads

Status: open.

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
