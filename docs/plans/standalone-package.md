---
id: 35
title: A fumarole other programs can carry in their package
status: in-progress
created: 2026-12-24
updated: 2026-12-24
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

Left: the macOS package. `bootstrap.py` needs the Windows SDK there before it reaches the Mac steamclient; the Windows
files should come ready-made from the Linux package.
