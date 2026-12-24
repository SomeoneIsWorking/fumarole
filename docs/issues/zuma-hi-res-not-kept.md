# Zuma's Revenge does not offer or keep Hi-Res when fumarole starts it

Status: open.

Asked for 2026-12-24 (openSU, Fedora; for the tablet): Zuma's Revenge (3620) has to offer Hi-Res and keep it when
`fumarole launch` starts it, on Android too. So far only wine-android's test tool sets the game up for it, by app.

Expected: any game on PopCap's Steam wrapper is set up from its own files before it first reads its settings, and
Hi-Res turned on in the options is still on after a second start.
