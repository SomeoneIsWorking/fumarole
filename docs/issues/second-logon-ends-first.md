# A second logon of the account ends the first

Status: fixed 2026-12-15 (below).

Seen 2026-12-15 on Fedora (openSU issue 311): two `fumarole list --json` runs 0.3 s apart. The
second, or the first, ended with "Steam logged this session off (EResult 34)", "[cm:error]
connection lost: WebSocket closed by server" and exited 1. openSU read that as a failed listing and
dropped the account's games. Two openSUs on one machine, a running game beside a listing, and two
devices sharing a copied sign-in (openSU's LAN login sharing) all log on like this.

Cause: `src/account/session.cpp` `Session::Session` sent the same fixed obfuscated private IP
(127.0.0.1 masked) with every logon. Steam uses it as the logon ID and ends the session of the
account whose ID a new logon repeats (EResult 34, LogonSessionReplaced). Steam itself allows many
sessions of one account at once (the Steam client and steamcmd, for example).

Fix: each logon sends a random non-zero logon ID of its own (`logon_id`).

Shown 2026-12-15:
- Fedora, two `list --json` runs 0.3 s apart: both exit 0 with 406 games each. The installed build
  from before the fix, run the same way, lost the second with EResult 34.
- Fedora and the ROG Ally at once, with Fedora's sign-in copied to the Ally through
  `auth --export` / `auth --import` (as openSU shares it), into scratch config and data dirs:
  both exit 0 with 406 games, logged on 70 ms apart.
