---
id: 10
title: Escape Goat shows no window under umu-run with GE-Proton11-19
status: resolved
symptom: Escape Goat (an XNA game) launched through fumarole with umu-run and GE-Proton11-19 shows no window within about two minutes
state_items: "Proton runner through its own launcher"
tags: launch, proton, steamclient
created: 2026-12-16
updated: 2026-12-16
---

# Escape Goat shows no window under umu-run with GE-Proton11-19

Reported 2026-12-16 by openSU's coordinator from openSU's proof on Fedora: Escape Goat, an XNA
game, launched through fumarole with `--wrapper umu-run` and GE-Proton11-19, had no window after
about two minutes.

Reproduced the same day in a scratch prefix, in openSU's order inside one headless Gamescope
(`fumarole prefix start`, then `fumarole launch 251370 --wine <GE-Proton11-19> --wrapper umu-run`):
`EscapeGoat.exe` ran for 2 minutes with no window, and the steamclient log ended its interface list
at `unknown interface version SteamUtils006`.

Cause: the game's `steam_api.dll` asks `SteamClient012` for `SteamUtils006`, which
`steamclient/legacy_sdk_specs.h` did not serve, so `SteamAPI_Init` failed and the game never opened
its window. Its `SteamworksNative.dll` also uses `STEAMREMOTESTORAGE_INTERFACE_VERSION011`, also
missing. Not specific to umu-run.

Fixed by serving both, with the slots its `SteamworksNative.dll` calls checked against a Ghidra
decompile (`docs/steamclient.md`). Same run after the fix: the log lists all 13 interfaces through
`STEAMUNIFIEDMESSAGES_INTERFACE_VERSION001`, the Gamescope shows a 1280x720 "Escape Goat" window,
and the frame is the game's "plays best with a Gamepad ... press ENTER" screen.
