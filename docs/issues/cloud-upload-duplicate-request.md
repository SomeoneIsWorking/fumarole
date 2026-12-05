# Exit cloud sync fails with DuplicateRequest on a file's begin-upload

Status: fixed 2026-12-05. Cause: `cloud_sync.cpp` `CloudSync::sync` paired the cloud listing,
the files here and the sync record by exact path. Steam lists names lowercased
(`savedgames/dustaet/…`), while Dust on the Mac had made `SavedGames/DustAET`. So each save was two
entries, and both went into the upload batch; Steam refused the second begin-upload of the same
file as a duplicate. On a case-sensitive host, the lowercase entry's file is missing, so the same
bug would have deleted the save from the cloud with upload on. Names now pair by their lowercased
form. Fedora, a scratch data dir with `Documents/SavedGames/DustAET` and the real sync record, no
upload: the old build listed 6 entries for 3 files (`0 current, 6 not uploaded`). The new build
listed 3 (`2 current, 1 not uploaded`), the one being a save Dust really rewrote after the last
download. Confirmed on the Mac by dxmt-mac at 7fd51b6 with upload on:
`fumarole cloud 236090` reported `3 current`, and a launch's launch and exit syncs both reported
`3 current`, with no EResult 29.

Reported 2026-12-05 by dxmt-mac (Mac, fumarole bd1fe24, Dust 236090 on runner
GE-Proton11-12-macos-3). At exit, on both of two launches, the cloud sync logged `upload batch …
begun: 3 uploads` and then failed with `Cloud.ClientBeginFileUpload#1 for …/game save 0.sav
refused with EResult 29` (DuplicateRequest).

Expected: the exit sync uploads the changed saves, or skips files the cloud already holds, without
an error.
