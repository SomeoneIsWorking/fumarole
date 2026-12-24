# The installers a game's own install script names do not run

Status: open, by choice, since 2026-12-25.

Steam also runs the `Run Process` entries of a script in the game's own depots; fumarole applies only its registry
values. The entries seen in the installed games are Visual C++ 2005 to 2010, DirectX and .NET 3.5 and 4.0 installers
(Binary Domain, Borderlands 2, Guacamelee, Lara Croft and the Guardian of Light) and Binary Domain's licence text files.
Wine brings its own of the first three, and Microsoft's .NET installers replace wine-mono in the prefix all games share
([shared-redistributables](../plans/shared-redistributables.md)), so running them could break games that work.

A game that needs one of them is the reason to change this: its entry then runs as the shared depots' do, with .NET ones
judged by `launch/pe_image.*`, text files left out, and a failure noted without stopping the launch.
