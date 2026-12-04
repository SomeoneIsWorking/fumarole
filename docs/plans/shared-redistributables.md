# Running a game's Steam redistributables in the shared prefix

Status: built 2026-12-04 (`docs/content.md` step 8, `docs/launch.md`). Proven on Fedora with
GE-Proton11-16: Dust reaches its title screen from a new prefix with no manual step (fumarole ran
DirectX, .NET 4.0 and XNA from Steam's scripts); Celeste (504230), at its title under wine-mono
before, reaches it again in that prefix after .NET 4.6.2 installs under Microsoft's 4.0.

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

## Wine steps for the .NET Framework

Proven by hand 2026-12-04 on Fedora with GE-Proton11-16 in a scratch prefix, ending at Dust's title
screen ("Press Any Key to Begin") with fumarole's steamclient signed in:

1. Remove wine-mono's MSI products (`Wine Mono Windows Support`; with a system Wine also
   `Wine Mono Runtime`) with `msiexec /x {product} /qn`: wine-mono registers .NET 4, and the
   Framework installer then thinks it is already there and installs nothing.
2. Delete Wine's placeholder `mscoree.dll` in `system32` and `syswow64` and set
   `HKCU\Software\Wine\DllOverrides` `mscoree` = `native`; otherwise Wine's builtin shim keeps
   loading wine-mono.
3. Run the Framework installer with `HKCU\Software\Wine` `Version` = `winxp64` (`winxp` in a
   32-bit prefix), then remove the value: on Windows 7 and later the installer leaves `mscoree.dll`
   to the OS and lays down only `mscoreei.dll`.
4. XNA 4.0 (`msiexec /i xnafx40_redist.msi /quiet /norestart`) then installs Microsoft's XNA into
   the Windows GAC, where Microsoft's CLR finds it; its mixed-mode `Microsoft.Xna.Framework.Graphics`
   imports `d3d9`/`d3dx9_41`, so the runner's wined3d must load (32-bit vkd3d in `syswow64` for a
   Proton runner).

The `DXSETUP.exe /silent` that the XNA MSI runs waited forever in a .NET shim dialog
(`mscoreei`, called from `dsetup32` for Managed DirectX, which asks for .NET 1.1); with the shim's
dialogs off it finishes.

Open: a game that lists only .NET 4.5 or later keeps wine-mono until a game with .NET 4.0 has
replaced it, since those installers need Microsoft's 4.0 underneath.
