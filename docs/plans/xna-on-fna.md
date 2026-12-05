# XNA games on the runner's FNA

Status: built 2026-12-05. fumarole starts an
XNA game through the runner's FNA loader, `fna/fna-launch.exe` (geproton-mac f6c6806), which
relinks its assemblies in memory; no game file is changed and no overlay is built
(`docs/launch.md`). On Fedora, with a runner that has no loader, the prepared command for Dust is
unchanged apart from `FUMAROLE_GAME`, and Dust reached its title screen. On the Mac (dxmt-mac,
runner -4 = geproton-mac 84c68e1, FNA fork 76281d6): the launch logged the route, `236090-fna.log`
began with `FNA3D Driver: D3D11 / D3D11 Adapter: Apple M2`, the game then stopped at its WMV
splash as decided, and `verify` stayed clean (871 files). In a new prefix the .NET 4.0 entry ran
instead of being skipped; that launch then failed in the wine-mono removal
(`docs/issues/wine-mono-removal-1605.md`).

Earlier, on 2026-12-05: an overlay folder of symlinks, relinked assemblies (`fna-relink`, first
on the host, then through Wine) and FNA's natives. It was proven on the Mac with runners -3, then
replaced at the user's request below.

## Assemblies loaded at run time, not rewritten (2026-12-05)

The user (Mac, relayed by dxmt-mac): "I don't like patching game files like Decky Framegen also
does that but I'm reluctant… I was thinking we can do it at runtime instead". The runner is
replacing `fna-relink` with `fna/fna-launch.exe`, a .NET Framework 4.0 loader. It runs the game's
exe in an AppDomain rooted at the game's folder and answers `Microsoft.Xna.Framework*` with FNA.
No assembly in the overlay is rewritten; it still places FNA's natives. Possibly needed from
fumarole: skipping the XNA redistributable on this route, since a GAC copy of XNA binds before the
loader's resolver (to be proven by dxmt-mac). The loader's contract arrived the same day and replaced
fumarole's relink and overlay.

## What was asked

The user (2026-12-05, Mac, relayed by dxmt-mac; recorded in opensu `docs/plans/dxmt.md`): "I
don't care about Dust running, I want fumarole + proton + DXMT and XNA working", and "I'm thinking
about both adding FNA to mac proton and DX9 to DXMT". The FNA route works on the Mac: Dust's
Windows build on FNA 26.12, FNA3D's Direct3D 11 through DXMT on `GE-Proton11-12-macos-2`
(geproton-mac 7f953e4, 6fb89e5). The redirect belongs in fumarole's launch, with the runner
supplying the pieces.

Contract, from Painted Wall (2026-12-05):

- FNA's files from the runner's `dist/fna` (`FNA.dll`, `FNA.NetStub.dll`, `SDL3.dll`,
  `FNA3D.dll`, `FAudio.dll`, `libtheorafile.dll`) go beside the game's exe, not in `x86/`.
- The game's XNA-referencing assemblies are relinked with the runner's `fna-relink`.
- WMV videos are converted to `.ogv` beside them. Dropped: see Video conversion cost below.
- Launch environment: `FNA3D_FORCE_DRIVER=D3D11` and `SDL_VIDEO_MINIMIZE_ON_FOCUS_LOSS=0`.
- All of it goes in an overlay folder; the install stays as Steam shipped it and `fumarole verify`
  passes.

Also asked, if fumarole's: a 64-bit stand-in for Dust's 32-bit `SteamWrapper.dll`, so the game can
run 64-bit without the 32-bit JIT's hitches. The user (2026-12-05, Fedora session): "64 bit
replacement is fine if it's not specific to Dust". It is: the DLL is Dust's own wrapper, its seven
`*_WRAPPER` exports and strings name Dust's achievements (`ACH_MeetHaley`), and the other
`SteamWrapper.dll` on this machine (Hades) is unrelated. Not built. The general form is in
`docs/ideas.md`.

## Design (to confirm against the runner)

- The runner offers FNA when it carries `dist/fna` (path relative to its `bin/wine` to be
  confirmed).
- A game takes the FNA route when it is a .NET program (`launcher/pe_image.*`'s test, host side)
  with an assembly beside it that references `Microsoft.Xna.Framework`.
- Overlay: `<data>/overlays/<appid>/<os>/`, a tree mirroring the install where every file is a
  symlink into the install except the ones the route replaces or adds (relinked assemblies, FNA's
  files, `.ogv` videos). The game starts from the overlay's exe in the overlay's directory, so the
  .NET loader finds the overlay's assemblies first. It is rebuilt when the install's build or the
  runner's FNA changes.
- The launch sets the two environment variables only on this route.

## Open questions for dxmt-mac

- The runner's layout: where `dist/fna`, `fna-relink` and the WMV converter sit, and how each is
  run (arguments, outputs, exit codes).
- The fix table: the in-place changes on the Mac's Dust install, path by path.
- Whether `fna-relink` also needs the original XNA assemblies or other references beside it.

## Video conversion cost (2026-12-05, Fedora session)

The user, on converting WMV videos to `.ogv`: "hmm this might be costly", then: "It would be a
mistake to take Dust as measurement, we aren't making a Dust emulator".

Converting re-encodes every second of a game's video before it can start. Its cost and disk use
grow with how much video a game ships, and some XNA games ship much more than Dust. FNA's
`VideoPlayer` decodes only Theora, and with a `.wmv` and no `.ogv` it crashes in Theorafile
(dxmt-mac), so the videos cannot be skipped. Conversion cannot be done lazily from outside the
game either.

The way out whose cost does not depend on the game is for the runner's FNA to play WMV itself
(Windows Media Video and Audio decoded where FNA reads video), which removes the conversion step.
That is the runner's (dxmt-mac).

The user decided (2026-12-05, Fedora session), on whether fumarole converts until then: "We don't
need any fallbacks, it can stay broken until then". fumarole does not convert videos; an XNA game
that plays a WMV video fails at that video until the runner's FNA plays WMV.

Done in the runner (dxmt-mac, runner -4: geproton-mac ef2b557 and 99a2751, FNA fork 6ad3ae5):
FNA plays `.wmv` through Media Foundation's Source Reader, with winedmo built against LGPL
FFmpeg 8.0.1. On the Mac, through fumarole ca73ace and Dust's unmodified files, the splash played
to the end (357 frames in 15.0 s, 1280x720 at 24 fps, stereo audio) and the game went on past it. Published as GE-Proton11-12-macos-4 (geproton-mac cc676cc), which carries `fna/fna-launch.exe`
and no longer ships `fna/relink` or `fna/tools`.
