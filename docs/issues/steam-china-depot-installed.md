---
id: 32
title: fumarole installs the Steam China depot of a game beside the world's one
status: resolved
symptom: a game's record has two depots of nearly the same size where Steam's manifest has one
state_items: "`fumarole install` (depot choice, keys, request codes, manifests, parallel chunks, flags, resume)"
tags: content, depots, steam-library
created: 2026-12-24
updated: 2026-12-24
---

# fumarole installs the Steam China depot of a game beside the world's one

Found 2026-12-24 on Fedora while comparing fumarole's records with Steam's manifests: Lossless Scaling
(993090) is recorded with depots 993091 and 993092, Steam's manifest of the same folder has 993091 only.

Cause: `src/content/platform.cpp:targets` did not read `config/realm`. App info marks 993091 `steamglobal`
and 993092 `steamchina`; both write the same files, so the last one downloaded won.

Fix: an entry of another realm than `steamglobal` does not apply. A depot rule run over the 46 manifests
of that desktop then leaves no depot Steam has that fumarole would not take; what it would take besides
is DLC the account does not own.

An install made before keeps the wrong files until `fumarole update <appid>` brings the right depot back.
