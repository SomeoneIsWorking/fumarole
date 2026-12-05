# XNA games on FNA, applied at launch as an overlay

Status: built 2026-12-05. On Fedora, Dust on GE-Proton11-16 (no `fna/`) still reaches its title
and gets no overlay. On the Mac (dxmt-mac, runner GE-Proton11-12-macos-3), with Dust's install
restored and verifying clean (871 files), the first launch built the overlay. Its relinked
`DustAET.exe` and `SteamWrapped.dll` were byte-identical to the hand-tested copies, FNA3D started
on Direct3D 11, and the game then stopped at its WMV splash in Theorafile, as decided. The second
launch reused the overlay, and `verify` stayed clean. With an `.ogv` splash dropped in by hand, the
game ran from the overlay.

`fna-relink` is `fna/relink/fna-relink.exe` (geproton-mac 66f6d11), a .NET Framework 4.0
program that fumarole runs through the runner's Wine in the game's prefix, so the host needs no
.NET (Android, arm64). Proven on the Mac (dxmt-mac, runner -3 sha256 4401034…): with the
overlay deleted, the launch updated the prefix, rebuilt the overlay through Wine, and the relinked
`DustAET.exe` and `SteamWrapped.dll` were byte-identical to the host-built ones. A prefix with no
.NET yet is open: `docs/issues/fna-relink-before-dotnet.md`. Coming from the runner (dxmt-mac): its SteamWrapped fix keyed to one
assembly goes, with FNA providing XNA's non-public `GraphicsAdapter.IsProfileSupported` instead.

## Assemblies loaded at run time, not rewritten (2026-12-05)

The user (Mac, relayed by dxmt-mac): "I don't like patching game files like Decky Framegen also
does that but I'm reluctant… I was thinking we can do it at runtime instead". The runner is
replacing `fna-relink` with `fna/fna-launch.exe`, a .NET Framework 4.0 loader. It runs the game's
exe in an AppDomain rooted at the game's folder and answers `Microsoft.Xna.Framework*` with FNA.
No assembly in the overlay is rewritten; it still places FNA's natives. Possibly needed from
fumarole: skipping the XNA redistributable on this route, since a GAC copy of XNA binds before the
loader's resolver (to be proven by dxmt-mac). fumarole's relink step is replaced once the loader's
invocation arrives.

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
