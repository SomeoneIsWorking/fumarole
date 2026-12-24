# bootstrap.py hides why a Windows tree did not configure

Status: fixed.

Reported by the Mac session (2026-12-01, Mac): when a Windows tree's configure fails,
`bootstrap.py` shows only the `CalledProcessError`, not the toolchain's `FATAL_ERROR` ("No x86
Windows SDK at …"). On the Mac it surfaced as "unable to find Ninja / CMAKE_C_COMPILER not set".
A missing SDK should be refused up front with the command that provides it.

Cause: CMake goes on past a fatal error in a toolchain file and prints its generator errors
after it. Fixed: `deps._xwin_root` finds and checks the splat before CMake runs and passes
`FUMAROLE_XWIN_ROOT`; with `HOME` pointed at an empty folder, bootstrap stops on the one line
naming the `xwin` command.

Since 2026-12-24 the Windows toolchain is llvm-mingw, which bootstrap downloads itself; the check
and the `xwin` command are gone.
