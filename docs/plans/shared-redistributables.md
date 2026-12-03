# Running a game's Steam redistributables in the shared prefix

Status: planned.

Decided by the user 2026-12-04 (relayed from the Mac's coordinator), for Dust: An Elysian Tail
(236090, [dust-needs-xna-redist](../issues/dust-needs-xna-redist.md)). The option they picked:

> Install Microsoft .NET 4.0 and XNA into the shared Wine setup. That's less work, but it changes
> the .NET runtime for every .NET game you play through fumarole.

chosen over a per-app prefix, knowing it changes the runtime for every .NET game. Asked of it:
Dust reaches a frame on Fedora, and a .NET game that already worked under wine-mono still runs.

The user, 2026-12-04 (to the Fedora session):

> We can add something like a wine dependency management and Steam already has those redists that
> come with the game so it shouldn't be a problem. You are fixing it in place which is great but
> you know fumarole itself should be able to handle these problems too

So fumarole owns it: a Wine dependency step driven by the redistributables Steam lists for the
game, with no manual prefix work.

## Design

- Install: the app's `sharedinstall` depots (`depotfromapp` 228980, Steamworks Common
  Redistributables) are fetched into `<data>/apps/Steamworks Shared`, the folder Steam names by
  228980's `installdir`, only the depots the app lists.
- Launch: before the game starts, each of those depots' `installscript.vdf` `Run Process` entries
  runs in the prefix, as Steam does on Windows, unless its `hasrunkey` registry key exists; the key
  is written when the process succeeds. `%INSTALLDIR%` is the shared folder's Windows path.
- Microsoft .NET Framework replaces wine-mono in the prefix: wine-mono is removed before the
  Framework installer runs, so `mscoree` is Microsoft's afterwards.
