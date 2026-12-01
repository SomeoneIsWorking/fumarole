# A refused cloud upload stops every later launch

Status: open.

Seen on the Mac (2026-11-28) with Dust: An Elysian Tail (236090). After the game exited (it had
failed on [SteamClient012](steamclient-old-interfaces.md)), the exit sync's
`Cloud.ClientBeginFileUpload` for `DustAET/save files/player1/game save 0.sav` was refused with
EResult 29 (DuplicateRequest). The next `fumarole launch` began the same three-file upload before
starting Wine, got EResult 29 again and stopped; Wine never ran, and openSU reported the game did
not start.
