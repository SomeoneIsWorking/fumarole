# `uploads_completed` is false in the exit-sync signal when nothing needed uploading

Status: open; Steam's own value unknown.

Seen 2026-12-05 by dxmt-mac (Mac, fumarole 7fd51b6, Dust 236090): an exit sync with nothing to
upload logged `exit sync done sent (uploads required false, completed false)`.
`CloudSync::sync` sets `uploads_completed` only after an upload batch ran, so with nothing
required it stays false. `CCloud_AppExitSyncDone_Notification` (fields `uploads_completed`,
`uploads_required`) carries no description of either field.

What Valve's client sends in this case is not known. Finding out means watching Valve's client
send `Cloud.SignalAppExitSyncDone#1` after an exit sync with nothing to upload. No effect has been
seen: the next launch's sync reported no pending work elsewhere.
