# Saves stay behind when the Wine build changes from Proton's to another

Status: resolved 2026-12-25 for the saves; open for the LIMBO crash.

Found 2026-12-25 on the M2 Mac, moving openSU from GE-Proton (Rosetta) to the arm64 Wine by hand.

- Proton's Wine names the Windows user `steamuser`, every other Wine the login name. `WinePrefix::folders`
  takes `steamuser` whenever that folder exists, so after the change the games read and write
  `users/<login>` while cloud saves are read from `users/steamuser`. `adopt_app_prefixes` moves files
  towards `steamuser` only.
- A plain Wine makes `Desktop`, `Documents`, `Downloads`, `Music`, `Pictures` and `Videos` links to the
  player's own folders. Games then save into `~/Documents`, which macOS guards with a permission question.
- LIMBO (48000, 32-bit) ends at once with a stack overflow on the arm64 Wine in a prefix GE-Proton made, and
  runs in one the arm64 Wine made (geproton-mac issue 12). Its cause is not known.

Expected: a runner change keeps every save, and `folders` names the user the chosen runner uses.

On this Mac the prefix was made anew, its six links replaced by real folders, and the files under
`users/steamuser` and `ProgramData` and the games' HKCU keys copied in. Dust's three saves then
matched the cloud's ("3 current").

## Fix

`launch/prefix_user.*`: both names lead to one folder, as umu links them, so nothing has to be carried at
a change of Wine build and a deleted save does not come back. The folder and its `Documents`, `Desktop` and
the like are made before Wine starts, so a plain Wine links none of them to the player's own.

A prefix already split is joined at its next use: the login's files move into `steamuser`'s, of two
different files the newer stays and the older is kept beside it, newer files games wrote into the
player's own `Documents` are copied back (only in folders games already had there, and the player's stay),
and the rest of the login's folder is kept as `<login>.before-joined`. `merge_files` no longer
replaces an older copy it kept before.

A prefix only a plain Wine ever used keeps its links to the player's folders, where its saves are.

## Shown on Fedora, throwaway prefixes and a made-up home

`fumarole prefix start` under GE-Proton 11-19, wine-staging 11.23 and GE-Proton again, a save written and the
folder listed each time. Before: wine-staging sees no save, writes its own into the player's `Documents`, and
GE-Proton does not see that one. Now: each sees all saves so far, and `Documents` stays the player's. The
prefix the earlier build had split shows all of them after one start. `prefix_user_test` covers the rules.

Not shown: the Mac's builds.
