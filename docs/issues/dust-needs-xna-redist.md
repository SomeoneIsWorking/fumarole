# Dust stops in SteamWrapped's XNA patch under wine-mono

Status: fixed 2026-12-04 by option 1, the user's choice
([shared-redistributables](../plans/shared-redistributables.md)): fumarole installs Dust's shared
depots and runs their scripts, so Microsoft's .NET 4.0 and XNA replace wine-mono in the prefix and
Dust reaches its title screen.

Found 2026-12-04 on Fedora with `wine_run 236090`, after `SteamAPI_Init` passed
([steamclient-old-interfaces](steamclient-old-interfaces.md)); the Mac (GE-Proton11-12) stops the
same way:

    FATAL UNHANDLED EXCEPTION: System.NullReferenceException
      at SteamWrapped.MethodUtil.MethodSignaturesEqual
      at SteamWrapped.MethodUtil.ReplaceMethod
      at SteamWrapped.SteamWraps.chk ()
      at Dust.Game1..ctor ()

## Cause

`SteamWrapped.dll` is not DRM. `SteamWraps.chk` (read with ilspycmd) looks up XNA's
`GraphicsAdapter.IsProfileSupported` twice, public and non-public instance, and overwrites each
with its own `GraphicsAdapterReplacement` method by patching the JIT-compiled code address.
Under Wine the XNA assemblies come from wine-mono's GAC (its FNA-based stand-ins), which have no
non-public `IsProfileSupported`, so the lookup is null. The patch itself only works on Microsoft's
CLR.

Installing Steam's XNA 4.0 redistributable (depot 229012 of app 228980,
`_CommonRedist/XNA/4.0/installscript.vdf`: `msiexec /i xnafx40_redist.msi /quiet /norestart`) does
not change it: the MSI puts Microsoft's assemblies in the Windows GAC, wine-mono still loads its
own, and Microsoft's XNA is mixed-mode, which Mono cannot run.

Dust's app info names three shared-install depots of 228980: 228990 (DirectX Jun2010), 229002
(.NET 4.0, `Microsoft .NET Framework 4.0.cmd`) and 229012 (XNA 4.0). fumarole skipped them.

## Options

1. Run the game's redistributables as Steam on Windows does: Microsoft .NET Framework 4.0, then
   XNA 4.0, in place of wine-mono. Doing that to the shared prefix changes every .NET game's
   runtime; a per-app prefix for such games keeps it to them.
2. Add the missing XNA members to wine-mono's FNA stand-ins upstream; the code-address patch would
   still need Microsoft's CLR, so this alone is unlikely to be enough.
