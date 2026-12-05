# A save missing here counts as changed here

Status: open.

Reported 2026-12-05 by dxmt-mac (Mac, fumarole bc0d68a, Dust 236090). The setup was a new data
dir whose `userdata` linked to the real one, so it held the real sync record, but its new prefix
held no saves. The sync logged all 3 saves as "changed here, not uploaded" and sent the exit sync
with "uploads required true". Upload was off, so nothing changed in the cloud.

In `CloudSync::decide`, a file recorded as synced but missing here is a local change, so the
action is a delete in the cloud. With upload on, that would delete the user's cloud saves whenever
the prefix loses them: a new or rebuilt prefix, or a moved data dir. Expected, to be settled
against what Steam does: a save missing here with an unchanged cloud copy is downloaded, not
deleted in the cloud.
