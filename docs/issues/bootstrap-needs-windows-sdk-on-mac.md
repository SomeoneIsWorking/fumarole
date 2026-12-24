# bootstrap.py cannot build the Mac half without the Windows SDK

Status: fixed 2026-12-24.

Reported by the Mac session (2026-12-01, Mac): without Microsoft's Windows SDK (an `xwin` download
whose licence has to be accepted) bootstrap stopped at the Windows trees, before the
`steamclient.dylib` step. The user asked on 2026-12-24 that no build need the SDK.

Cause: `tools/fumarole_tools/deps.py` built the Windows trees with clang-cl against that SDK. Fixed:
they build with a pinned llvm-mingw it downloads itself. On the Mac `bootstrap.py` runs to its end and
stages both Windows steamclients, both launchers and `steamclient.dylib`.
