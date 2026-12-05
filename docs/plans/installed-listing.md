# `fumarole installed`: the installed builds, for front ends

Status: built 2026-12-05. On Fedora `fumarole installed --json` listed the eight builds in the
data dir, also from inside a network namespace with no interfaces (`unshare -rn`).

## Why (2026-12-05)

Painted Wall read `installed/*.vdf` directly. When 96d96a1 moved the records to
`installed/<appid>/<os>.vdf`, every fumarole install disappeared from Painted Wall on Fedora until
Painted Wall 25cce56d followed. Painted Wall asked for a listing command so it stops reading the
files. It needs appid, name, os, path, state and buildid per install. The command must work offline
with no sign-in, since Painted Wall lists installs at every library refresh. The user left the call
to us ("I'm not sure, figure it out please").

## Design

- `fumarole installed [--json]`: every recorded build, read from the store only (no network, no
  account).
- Text: one line per build, `appid  os  state  path`, tab-separated.
- JSON: one array, one object per build:
  `{"app_id":236090,"name":"...","os":"windows","path":"...","state":"installed","build_id":"..."}`.
  `state` is `installed` or `installing` (an install not finished or interrupted).
- Order: by appid, then OS name.
- Shared-install apps (228980, Steamworks Common Redistributables) are listed like any other.
