---
id: 35
title: A fumarole other programs can carry in their package
status: done
created: 2026-12-24
updated: 2026-12-30
---

# A fumarole other programs can carry in their package

openSU installed without a matching fumarole tells the player its fumarole is too old and has nothing to give them
(openSU issue 523, seen on the Mac). openSU's packages will carry one, so fumarole needs a build that runs where it is
unpacked.

- `tools/fumarole_tools/package.py` builds `fumarole` with its libraries inside (`FUMAROLE_STANDALONE`) in the
  steamclients' build image and packs it with the steamclients and the licences.
- SHA-1 moved from OpenSSL to mbedTLS, which was already inside: one library fewer. It hashes 852 MB/s instead of 2223
  on the desktop, still faster than a disk or connection feeds a verify or an install.
- A release on GitHub holds the package; openSU pins it by checksum.

Shown 2026-12-24 on Fedora: the unpacked package needs only the C library (glibc 2.38 symbols), signs in and lists the
library.

Shown 2026-12-24 on Fedora for the Windows files llvm-mingw builds: `steamclient_vtable_check.exe` builds all 142
versions on x86 and x64, and Snakebird (x86) and I Am Fish (x64) reach their title menus, started by openSU from a copy
of the player's prefix. A build tree another toolchain configured starts afresh in `bootstrap.py`; CMake cannot move one.

macOS, 2026-12-30: `tools.fumarole_tools.package` on a Mac builds the program for Apple silicon from the steamclient's pinned
libraries, with libpng and libqrencode added. It needs only macOS 13.3 or newer (`otool` shows nothing outside the system), is signed ad hoc, and
the tool refuses a program that links anything else or names the build machine's folders.

Shown on the M2: the unpacked package draws a QR code, lists the account's 407 games, and starts Slay the Spire's Windows build
(646570) hidden up to its window and sound. No sign-in was finished with the QR code.
