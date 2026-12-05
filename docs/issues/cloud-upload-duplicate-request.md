# Exit cloud sync fails with DuplicateRequest on a file's begin-upload

Status: open.

Reported 2026-12-05 by dxmt-mac (Mac, fumarole bd1fe24, Dust 236090 on runner
GE-Proton11-12-macos-3). At exit, on both of two launches, the cloud sync logged `upload batch …
begun: 3 uploads` and then failed with `Cloud.ClientBeginFileUpload#1 for …/game save 0.sav
refused with EResult 29` (DuplicateRequest).

Expected: the exit sync uploads the changed saves, or skips files the cloud already holds, without
an error.
