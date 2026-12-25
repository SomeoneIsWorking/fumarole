---
id: 38
title: Steam cannot make a game's program when openSU runs it under umu-run
status: resolved
symptom: "Steam's program maker: failed the sign-in given is not an account `auth --export` printed"
created: 2026-12-25
updated: 2026-12-25
---

Seen on 2026-12-25 with Lara Croft and the Guardian of Light started from openSU on Fedora, GE-Proton 11-19 through umu-run.

Cause: the account went to `fumarole-make-program.exe` over stdin, and Windows programs under umu-run get none. The runs
before it used Wine by itself.

Fix: the account goes through a file only the player can read, in Steam's folder in the prefix; the program deletes it once
read. stdin only tells the program that its caller lives.

Shown on 2026-12-25 from openSU with e3aa195: the program was made in 49 s and the game opened its setup window.
