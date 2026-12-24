# Games with Custom Executable Generation start only through Steam

Status: will not be served, since 2026-12-25.

Lara Croft and the Guardian of Light (35130, Fedora 2026-12-24 and -25, wine-staging 11.23) gets all its Steam
interfaces, signs in, finds its licence and ends by itself with status 0 about three seconds later, without a window. Its
program is built as `win32_gmceg` and asks the Steam client over a channel of its own (`STEAM_DRM_IPC`,
`STEAM_START_ACK_EVENT_`), leaving `lcgol.exe.<n>.STEAMSTART` beside it. Valve makes each buyer's executable for
their account, and the client answers for it. Answering in the client's place would be imitating the copy protection, so
fumarole does not.

`launch` refuses such a game and says that it starts only through Steam. App info marks the file (`config/checkguid`)
in 17 of the 997 owned apps seen; `config/cegpublickey` alone does not decide it (Borderlands 2 has it and starts).
Only the file itself shows whether this build still asks, so `install` does not know beforehand.
