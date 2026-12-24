# LIMBO stops on a pixel shader error with Wine's own shader compiler

Status: open.

Seen 2026-12-24 on Fedora (wine-staging 11.23, a new scratch prefix, `wine_run 48000`, run `20261224-212514`): past
Steam, LIMBO (48000, Windows build) shows a message box, "Pixel shader error: <anonymous>:19:20: E5000: syntax error,
unexpected ';'", and goes no further. Expected: its title screen.

## Cause

`limbo.exe` compiles its shaders at start through `d3dx9_43.dll`. In a new prefix that and `d3dcompiler_43.dll` are
Wine's own, whose HLSL compiler rejects one of the shaders. With Microsoft's two files in `syswow64` and
`--dll-overrides "d3dx9_43,d3dcompiler_43=n,b"` the same build reaches its title screen (run `20261224-212909`).

The game brings the installer for them, `DirectX_Redist/DXSETUP.exe`, but its depot has no `installscript.vdf` and its
app info names no shared redistributable depot, so `fumarole launch` has nothing that tells it to run it. The shared
prefix on Fedora has Microsoft's files already, from another game's installer; LIMBO has not been run in it. A prefix
where no such game was started stops at the message box.

## Left

- How a game whose files hold a DirectX installer nothing names gets it run, without a rule for this one game.
- A run without the override, in a prefix where an installer put the files.
