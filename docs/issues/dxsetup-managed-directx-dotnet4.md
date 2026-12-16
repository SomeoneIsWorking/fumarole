---
id: 3
title: DirectX DXSETUP fails (-9) installing Managed DirectX 1.1 when .NET 4 is present
status: resolved
symptom: a game's DirectX Jun2010 redistributable refuses to install, so the launcher does not start the game
state_items: ""
tags: launch, redistributables, directx, dotnet, wine
created: 2026-12-16
updated: 2026-12-16
---

# DirectX DXSETUP fails (-9) installing Managed DirectX 1.1 when .NET 4 is present

A game whose common redistributables include DirectX Jun2010 (Devil May Cry 5, among others) could
not launch: the launcher runs the redist install scripts first and refuses to start the game when
one fails, and `DXSETUP.exe /silent` exited `4294967287` (`-9`, "Internal or unsupported error").

## Root cause

`DirectX.log` shows the core d3dx9/XAudio/XACT DLLs install fine, then DXSETUP tries its legacy
Managed DirectX 1.1 (MDX) component: `CFusion::CFusion(): LoadLibraryShim() failed, error =
0x80131700` (no compatible .NET runtime). On a machine with no .NET, DXSETUP skips MDX and succeeds;
but the shared Wine prefix carries Microsoft .NET 4 (installed for Celeste/Xalia), so DXSETUP finds
mscoree, attempts MDX 1.1, which cannot activate on .NET 4, and `dsetup32` makes that failure fatal.
The existing `COMPlus_NoGuiFromShim` only suppresses the shim's dialog; it does not stop the failure.

## Resolution

`install_scripts.cpp` disables `mscoree` while DXSETUP runs, so it skips MDX as on a machine without
.NET, then succeeds (exit 0, d3dx9 installed). Wine reads a DLL override from the Unix environment or
`HKCU\Software\Wine\DllOverrides`, not from a Win32 `SetEnvironmentVariable` a child inherits, so the
override is set in that registry key and restored exactly when DXSETUP exits. No supported game uses
Managed DirectX 1.1.
