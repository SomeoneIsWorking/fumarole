---
id: 14
title: A message answered right after logon went out without the session's id, and Steam logged off
status: resolved
symptom: "[session:error] Steam logged this session off (EResult 2)" about 60 ms after "logged on"
state_items: "Friends list"
tags: cm, session, logon
created: 2026-12-16
updated: 2026-12-16
---

# A message answered right after logon went out without the session's id, and Steam logged off

Seen 2026-12-16 on Fedora with the uncommitted friends build: four sign-ins, three of them from the
steamclient in games, ended with "Steam logged this session off (EResult 2)" about 60 ms after
"logged on". That build answers Steam's `ClientFriendsList` on the reader thread at once, with
`ClientRequestFriendData`.

Cause: `account/session.cpp` `Session::Session` set `cm::Client`'s steam id and session id only
after its waiter woke on `ClientLogOnResponse`. Meanwhile the reader thread went on dispatching the
messages Steam sends in the same batch. A handler that sent a reply in that window used the
anonymous header (steam id of an anonymous user, session 0), and Steam ended the session with
EResult 2 (Fail). Before the friends list, no handler sent anything from the reader thread, so
nothing showed it.

Fix: `cm::Client::dispatch` (`src/cm/client.cpp`) takes the steam id and session id from
`ClientLogOnResponse`'s header under its lock, before any later message is handled.
`Client::set_session` is gone.

Shown 2026-12-16 on Fedora, after the fix: the friends probe (run `20261216-204603-friends`) and
Risk of Rain 2 (run `20261216-204637`) both sign in, get the 13-entry friends list, and ask for
its personas at once, with no logoff.
