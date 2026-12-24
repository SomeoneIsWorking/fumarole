---
id: 37
title: Packages carry the build machine's folder paths
status: resolved
symptom: "`strings` on a packaged fumarole or steamclient shows paths under the home folder of whoever built it"
tags: [package, privacy]
created: 2026-12-24
updated: 2026-12-24
---

# Packages carry the build machine's folder paths

Found 2026-12-24 while the Android package was made. Distinct paths under the home folder, in the packages of 7a630b6 (Linux) and
25868a1 (Android): `fumarole` 79, `steamclient.so` 80 and 77, `steamclient.dll` 3 and `steamclient64.dll` 2 with Microsoft's
compiler, 60 and 57 with llvm-mingw, `fumarole-launch*.exe` 1 each, `libfumarole.so` 1.

Cause: `__FILE__` in the libraries' sources (mbedTLS, abseil, protobuf), in their headers and in the generated messages, which
the build names by absolute path.

Fixed 2026-12-24: `cmake/PlainPaths.cmake` takes the repository's, Lucent's and the dependency prefix's folders out of every
file name a compiler or lld writes. fumarole's own build and each dependency's include it (`deps.plain_path_args`), a prefix
made from another recipe is built again, and `package.py` refuses a file that names the builder's home folder. The Linux and
Android packages made this way name it nowhere. The Windows files keep the paths of the machine llvm-mingw was built on.
