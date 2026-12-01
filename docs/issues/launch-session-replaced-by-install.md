# A launch is logged off with EResult 34 when another session signs in

Status: open.

Found 2026-12-01 on the Mac by mac-rc: Snakebird (357300) under fumarole's steamclient signed in,
read its schema and stats, then 25 s in: `[session:error] Steam logged this session off (EResult
34)` and `[cm:error] connection lost`. 34 is LogonSessionReplaced: another logon with the same
account replaced it, likely a `fumarole install` run at the same time. A launch and an install
should share one logon instance or use distinct instance ids so neither ends the other.
