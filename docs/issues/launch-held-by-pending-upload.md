# A pending upload from another client stops the launch

Status: fixed 2026-12-07; launches go ahead with a warning.

The player, 2026-12-07 (MacBook Air guest, Painted Wall hosting on Fedora): a screenshot of
Roboquest's details page with the toast "Roboquest on fedora: the game ended", and "why?".

`fumarole launch 692890` stopped about two seconds in on
`Cloud.SignalAppLaunchIntent#1 for app 692890 refused with EResult 108` (TooManyPending), before
the sync and before Wine. The reply's body still listed one pending operation: machine `fedora`, an
upload pending (`ECloudPendingRemoteOperation` 3), updated 2026-12-02 15:21:19 +03. That is the
desktop Steam client on the same PC, whose session ended a second later, before it uploaded
Roboquest's saves. Steam refuses every launch intent sent with `ignore_pending_operations` false
while that upload is pending; the Steam client asks the player and sends the intent again with it
true ("Play anyway").

Since 2026-12-07 `AppCloud::signal_launch_intent` logs each pending operation, and on that refusal
sends the intent again ignoring them, as Steam's "Play anyway" does (`docs/cloud.md`, Flow). The
sync's conflict check still guards the files. On Fedora the same launch now reads
`machine fedora has an upload pending`, `Steam held the launch for those; launching anyway`,
downloads Roboquest's four cloud files and reaches Wine.

The stale pending upload stays on Steam's side until the desktop Steam client on Fedora signs in
again and finishes or drops it.
