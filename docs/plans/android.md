---
id: 36
title: fumarole on Android
status: in-progress
created: 2026-12-24
updated: 2026-12-24
---

# fumarole on Android

The user wants to play Steam's Windows games on an Android tablet itself, Hades first (openSU issue 525). openSU's app
carries fumarole and runs it as a program, with a Wine for Android it downloads. Windows builds only: a Linux build
needs a desktop's libraries.

## The program

`tools.fumarole_tools.package --android` builds it with the NDK (`deps.py`, `ANDROID_ARM64`, API 28) from the same pinned
releases as the desktop package and packs `libfumarole.so`, `windows/` and `LICENSES.txt`. An app may only execute what
is in its native library folder, and Android unpacks only names of that form there; the file is a program all the same.
It needs Android's own libraries alone.

What the app gives it, in the environment:

| Variable | Folder |
|---|---|
| `FUMAROLE_CONFIG_DIR` | the stored sign-in and choices |
| `FUMAROLE_DATA_DIR` | install records, the prefix, logs, and games when `--into` names no folder |
| `FUMAROLE_WINDOWS_DIR` | the package's `windows/`, unpacked |
| `WINEDLLOVERRIDES` | what the Wine there needs (DXVK, no Mono); a launch adds to it |

Games go where `install --into DIR` says. `launch --desktop shell,2560x1600,android --wine <engine>/arm64-v8a/bin/wine`
runs one inside the desktop Wine's Android driver shows (`docs/launch.md`).

## What differs there

- Root certificates are a folder whose place depends on the version (`net/tls_roots_android.cpp`).
- Log lines go to stderr, as on a desktop, not to logcat (`platform/diagnostics_android.cpp`).
- The downloaded Wine lies in the app's data, which an app for Android 10 or later may map but not execute; the system's
  linker is started with it instead (`platform/program_android.cpp`).
- `wine.inf` is not where a desktop Wine has it, so no prefix update runs before the game: the first start inside the
  desktop makes the prefix.
- fumarole makes no hard links, which the app's storage refuses.

## Left

The first run on a device: sign-in, an install and a launch.
