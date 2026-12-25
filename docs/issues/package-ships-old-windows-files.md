---
id: 39
title: A package carried Windows files older than its commit
status: resolved
symptom: a fix in fumarole-make-program.exe was pushed, packaged and installed, and the old program still ran
state_items: []
tags: [packaging]
created: 2026-12-25
updated: 2026-12-25
---

`tools/fumarole_tools/package.py` and `install.py` copied the Windows files and steamclients from `build/agent/src`, which only
`bootstrap.py` builds; both said to run that first and checked no more than that the files exist. The packages of 716a321
carry the program maker of the commit before.

Both now build everything they copy (`bootstrap.build_all`), which takes seconds when nothing changed.
