---
id: 37
title: Packages carry the build machine's folder paths
status: open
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

To do, before the first release: `-ffile-prefix-map` for the repository, the dependency prefix and Lucent, on fumarole's own build
and, through `CMAKE_PROJECT_INCLUDE`, on each dependency's in `tools/fumarole_tools/deps.py`, whose prefixes have to be built again;
and `package.py` refuses a file that names the home folder.
