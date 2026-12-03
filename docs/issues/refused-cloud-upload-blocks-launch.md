# A refused cloud upload stops every later launch

Status: launches go ahead (2026-12-03); why Steam refuses the upload is open.

Seen on the Mac (2026-11-28) with Dust: An Elysian Tail (236090). After the game exited (it had
failed on [SteamClient012](steamclient-old-interfaces.md)), the exit sync's
`Cloud.ClientBeginFileUpload` for `DustAET/save files/player1/game save 0.sav` was refused with
EResult 29 (DuplicateRequest). The next `fumarole launch` began the same three-file upload before
starting Wine, got EResult 29 again and stopped; Wine never ran, and openSU reported the game did
not start.

Since 2026-12-03 a failed launch or exit sync is a warning (`docs/cloud.md`, Flow): on the Mac the
same refusal now reads `cloud sync failed, launching with the files here: ... EResult 29` and Wine
starts. The upload itself is still refused every time, so Dust's saves don't reach the cloud from
the Mac.
