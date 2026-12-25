# Saves stay behind when the Wine build changes from Proton's to another

Status: open.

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
