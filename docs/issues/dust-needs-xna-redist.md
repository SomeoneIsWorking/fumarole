# Dust stops in SteamWrapped's XNA patch under wine-mono

Status: open.

Found 2026-12-04 on Fedora with `wine_run 236090`, after `SteamAPI_Init` passed
([steamclient-old-interfaces](steamclient-old-interfaces.md)):

    FATAL UNHANDLED EXCEPTION: System.NullReferenceException
      at SteamWrapped.MethodUtil.MethodSignaturesEqual
      at SteamWrapped.MethodUtil.ReplaceMethod
      at SteamWrapped.SteamWraps.chk ()
      at Dust.Game1..ctor ()

`SteamWrapped.dll` is not DRM: it swaps XNA's `GraphicsAdapter.IsProfileSupported` and
`ValidateGraphicsDeviceInformation` for its own at run time, finding them by reflection. Under Wine
the `Microsoft.Xna.Framework*` assemblies come from wine-mono's GAC (its FNA-based stand-ins), which
lack those members, so the lookup is null. On Windows Steam installs .NET 4 and the XNA 4.0
redistributable from shared-install redistributable depots first; fumarole skips those depots
(`docs/content.md`, project-state: shared-install redistributables missing).

Proper fix: run a game's Steam install script redistributables (XNA 4.0 for Dust) into the prefix
on first launch, as Steam does.
