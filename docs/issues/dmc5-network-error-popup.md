# Devil May Cry 5 boots to "A network error has occurred"

Status: open.

Reported 2026-12-16 (Fedora, through the fedora session): Devil May Cry 5 (601150) under fumarole
shows its "A network error has occurred" popup at boot before the title screen. The machine has
internet, so the earlier note that Capcom's RE_NET backend is unreachable headless and optional is
unproven. Wanted: the title screen with no popup. Suspected cause: a steamclient call RE_NET uses for
Capcom sign-in (auth or web API ticket, encrypted app ticket, leaderboard, friend count, or a call
result it waits on) is unserved or answered wrongly.
