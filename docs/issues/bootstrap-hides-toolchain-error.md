# bootstrap.py hides why a Windows tree did not configure

Status: open.

Reported by the Mac session (2026-12-01, Mac): when a Windows tree's configure fails,
`bootstrap.py` shows only the `CalledProcessError`, not the toolchain's `FATAL_ERROR` ("No x86
Windows SDK at …"). On the Mac it surfaced as "unable to find Ninja / CMAKE_C_COMPILER not set".
A missing SDK should be refused up front with the command that provides it.
