---
id: 44
title: A game whose launch option names no working folder started in its program's folder
status: resolved
symptom: Slay the Spire's Windows build shows a Java error box and never starts
state_items: "`fumarole launch` (prefix, staging, environment, launch option from PICS, `--json`)"
tags: launch
created: 2026-12-29
updated: 2026-12-29
---

# A game whose launch option names no working folder started in its program's folder

Reported 2026-12-29 on the Mac. Slay the Spire's option runs `jre/bin/javaw.exe -jar
desktop-1.0.jar` with no `workingdir`; the jar is at the top of the install.
`wine_launch.cpp:WineLauncher::prepare` took the program's own folder. Steam takes the install
folder, and so does fumarole now.
