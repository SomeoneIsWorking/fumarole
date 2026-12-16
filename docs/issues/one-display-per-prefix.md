---
id: 8
title: Games of one prefix on different X displays crash each other
status: wontfix
symptom: a game dies with X BadWindow (X_UnmapWindow) when a game on another display starts or stops
state_items: "Games side by side in the shared prefix"
tags: launch, shared-prefix, wine, x11
created: 2026-12-16
updated: 2026-12-16
---

# Games of one prefix on different X displays crash each other

Found 2026-12-16 on Fedora, running games side by side through `wine_run`, which gives each run its
own headless Gamescope and so its own Xwayland display.

Observed three times: runs `20261216-115503` (Snakebird), `20261216-115728` and
`20261216-120440` (Bloons TD 6). The game dies with Xlib's `BadWindow` on `X_UnmapWindow`, resource
`0x600001`, when another game of the prefix starts or stops on another display.

Cause: one prefix is one Wine session with one desktop window, owned by the session's
`explorer.exe` and created on the display it was started from; Wine processes on another display
act on window ids that do not exist there. Wine's design, not fumarole's.

Not fixed in fumarole: every game in a prefix and the prefix's holder run on one display. openSU
does that (told 2026-12-16). `wine_run --alongside` puts its games on one Gamescope. Since issue 9,
a launcher or holder on another display than the session's is refused (exit 4) instead of starting
a game that would crash (`launcher/session_display.*`).
