# `install` without `--os` replaces a Windows install with the host's build

Status: fixed 2026-12-04: `Installer::install` takes an unset OS as the recorded build's (else the
host's); `fumarole install 236090` with no `--os` then kept the Windows build (0 chunks fetched).

Found 2026-12-04 on Fedora: Dust (236090) was installed with `--os windows`; a later
`fumarole install 236090` (to fetch its new shared depots) chose the Linux depot 236092, since the
OS defaults to the host's, removed the Windows build's files and installed the Linux build in the
same folder. `install --os windows` put the Windows build back.

Expected: with no `--os`, installing an app that already has a record keeps the recorded OS, as
Steam keeps a game's platform until the user changes it.
