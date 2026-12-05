# A save missing here counts as changed here

Status: fixed 2026-12-05. Cause: `cloud_sync.cpp` `decide` took a synced file missing here as a
local delete in every sync. Valve's docs leave the case open, but tie local changes to the game's
session ("matching files which change during the session will be uploaded ... immediately
afterward"). A missing file is now a delete only in the exit sync; before a session it is
downloaded. Fedora, a scratch data dir with the real record and no saves, upload off: main
reported 3 "changed here, not uploaded" (deletes). The fix reported 3 downloaded, and the files
matched the cloud. With one save then deleted, an exit sync still reported it as changed here, and
the other two as current.

Reported 2026-12-05 by dxmt-mac (Mac, fumarole bc0d68a, Dust 236090). The setup was a new data
dir whose `userdata` linked to the real one, so it held the real sync record, but its new prefix
held no saves. The sync logged all 3 saves as "changed here, not uploaded" and sent the exit sync
with "uploads required true". Upload was off, so nothing changed in the cloud.

In `CloudSync::decide`, a file recorded as synced but missing here is a local change, so the
action is a delete in the cloud. With upload on, that would delete the user's cloud saves whenever
the prefix loses them: a new or rebuilt prefix, or a moved data dir. Expected, to be settled
against what Steam does: a save missing here with an unchanged cloud copy is downloaded, not
deleted in the cloud.
