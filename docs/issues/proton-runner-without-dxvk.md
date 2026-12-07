# Under GE-Proton, games render through wined3d instead of DXVK and VKD3D-Proton

Status: open.

The player, 2026-12-07 (MacBook Air guest, Painted Wall hosting on Fedora), with a screenshot of
Roboquest's hub, floor black and highlights blown: "this is weird, the game shouldn't be looking
like this". Then: "Why man why? It's supposed to use GEProton".

Roboquest (692890) ran under GE-Proton11-17's `files/bin/wine` with `d3d11.dll` and `dxgi.dll` from
`files/lib/wine/x86_64-windows` and `libvkd3d-1.dll` from `files/lib/vkd3d`: Wine's own wined3d,
not the build's DXVK (`files/lib/wine/dxvk`) or VKD3D-Proton (`files/lib/wine/vkd3d-proton`). A
frame taken from Gamescope's PipeWire node on the host is as dark as the guest's (luma median 14 of
255), so the stream carries what the game draws.

Cause: `WineLauncher::prepare` (`src/launch/wine_launch.cpp`) runs the Proton build's bare `wine`.
Proton's DXVK and VKD3D-Proton are put in place by its own launcher (`proton`, which copies them into
the prefix's `system32`/`syswow64` and sets them native), and fumarole never runs it. So every
Steam game fumarole runs under GE-Proton gets Wine's Direct3D, while Painted Wall's GOG and Epic
games, which run through umu-run and Proton's launcher, get DXVK.
