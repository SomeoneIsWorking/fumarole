---
id: 16
title: The SteamStub shell cannot write into the game under GE-Proton through umu
status: open
created: 2026-12-20
---

# The SteamStub shell cannot write into the game under GE-Proton through umu

Seen 2026-12-20 on the Ally through openSU: I Am Fish (1472560), a SteamStub game, never starts.
`fumarole-launch64.exe` starts it suspended, and in `launcher/process_inject.cpp:inject_dll`
`VirtualAllocEx` succeeds but `WriteProcessMemory` fails with error 5 (access denied), so the
launcher ends the game and exits 1; `fumarole launch` still ends 0.

The run: GE-Proton11-19 through umu-run (umu-launcher 1.4.4, steamrt4), with openSU's shared
session (`fumarole prefix start`) holding the prefix in one pressure-vessel container and the game
started by a second umu-run. The shell was proven with DMC5 under plain Wine only.

Seen again 2026-12-23 on Fedora, the same game, runner and step, right after its first install there.

Known so far: Yama `ptrace_scope` is 0 on the Ally and on Fedora, so ptrace policy is not it. The
session's wineserver runs in its container's own user namespace (NoNewPrivs 1), not the host's; the
game runs in a second container, likely the reason the write is refused.

Deferred, as the player decided: openSU is dropping umu (openSU plan 375), so this is rechecked
once games run under Proton without umu, not fixed under umu.

Rechecked 2026-12-23 without umu, on Fedora under openSU's own build of Proton's Wine (openSU plan
375), on a copy of the player's prefix: the write succeeds and the game reaches its main menu, with
sound and with the account's achievements read. Two further causes were in the way, both here:

- The game ended with status 5 and the log said `cannot load the genuine steamclient (error 998)`.
  Proton's loader sends the imports of any `steamclient64.dll` to `ntdll`, as the front of a running
  Steam. `launch/wine_launch.cpp:prefix_command` now sets `PROTON_DISABLE_LSTEAMCLIENT=1`.
- The game then stayed at its title with `Shell initialised 0`: it asked for `SteamUser020`, which was
  not served ([unserved-interface-versions](unserved-interface-versions.md)).

Under umu the write is still refused, so the game does not start there. Open until openSU ships its
own Wine build to the player.

Fixed 2026-12-23: a launch whose launcher exits 1 ended `fumarole launch` with 0, so openSU reported
only "closed before it showed a window". Neither umu nor Wine lost the status: every way out of
`launcher/main.cpp:run_game` closed the launch's job, which ends the launcher, a member of it, with 0.
A game's own exit status was lost the same way. The job's handle now stays open until the process ends.
