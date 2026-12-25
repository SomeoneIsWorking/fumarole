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

Lucent's `wine_prefix`: both names lead to one folder, as umu links them, so nothing has to be carried at
a change of Wine build and a deleted save does not come back. The folder and its `Documents`, `Desktop` and
the like are made before Wine starts, so a plain Wine links none of them to the player's own.

A prefix already split is joined at its next use: the login's files move into `steamuser`'s, of two
different files the newer stays and the older is kept beside it, newer files games wrote into the
player's own `Documents` are copied back (only in folders games already had there, and the player's stay),
and the rest of the login's folder is kept as `<login>.before-joined`. `merge_files` no longer
replaces an older copy it kept before.

A prefix only a plain Wine ever used keeps its links to the player's folders, where its saves are.

## A prefix the other Wine cannot open

On the Mac a prefix the arm64 Wine made or updated no longer opens in the Rosetta GE-Proton build ("could not
load kernel32.dll, status c000007b"). `wine_prefix` gives a Wine for another processor a prefix of its
own beside the shared one, whose `users` and `ProgramData` lead to the shared one's: the saves are the same
files, and nothing starts the old Wine. The games' registry keys, where Unity games keep settings and some
progress, are carried as text both ways before each start, the later written staying and
the replaced one kept in `user.reg.older`. Programs the games' install scripts put in one prefix are installed again in the other.

## Shown on Fedora, throwaway prefixes and a made-up home

`fumarole prefix start` under GE-Proton 11-19, wine-staging 11.23 and GE-Proton again, a save written and the
folder listed each time. Before: wine-staging sees no save, writes its own into the player's `Documents`, and
GE-Proton does not see that one. Now: each sees all saves so far, and `Documents` stays the player's. The
prefix the earlier build had split shows all of them after one start. `prefix_user_test` covers the rules.

Two kinds of prefix, the same day: wine-staging stood in for the arm64 Wine (the shared prefix's `kernel32.dll` marked
arm64), GE-Proton 11-19 took `prefix-x86_64`, then each started once more. Each start listed every save so far under
its own user name, `reg query` gave the value the other Wine had written last, and `user.reg.older` kept the replaced
ones. No old Wine was started to carry them.

Not shown: a second prefix under a wrapper such as umu-run.

## On the M2 Mac, a copy of the player's prefix, 2026-12-25

The copy was made by the arm64 Wine (`wine-arm64-1a76d2f-fex-abc1333`); the other build was `GE-Proton11-12-macos-14`.

- Under the arm64 Wine `steamuser` leads to the login's folder, every save stays, and LIMBO draws its picture.
- GE-Proton takes `prefix-x86_64`. Files each Wine wrote into `Documents` were seen by the other, a registry value
  written last by one was read by the other, Tacklebox's 18 values came across, and nothing landed in the player's
  own `Documents`.
- Making `prefix-x86_64` took 435 s and left `syswow64` empty, so 32-bit programs and the prefix's holder ended with
  status 53: this Wine carries no Mono and waited in `control.exe appwiz.cpl install_mono`. With
  `WINEDLLOVERRIDES='mscoree=d;mshtml=d'` it took 11 s and was whole. The half-made prefix was used again at the next start.
- Not tried: a prefix GE-Proton made, opened by the arm64 Wine (waits for geproton-mac issue 12), and a game drawn from
  `prefix-x86_64`.

## A prefix left half made

Two causes. `launch/prefix_update.cpp:update_prefix` let Wine register `mscoree` for a build without Mono, which opens
an installer window. And `launch/wine_prefix.cpp:needs_update` believed `.update-timestamp`, which wineboot writes before it
sets anything up, so a stopped setup looked done. Both are fixed there (docs/launch.md, Prefix update).

Shown on Fedora, 2026-12-25, in throwaway prefixes:

- GE-Proton 11-19 with its Mono taken out, on a hidden screen (without a display the window cannot open and nothing waits).
  Before: still waiting in `install_mono` after 60 s, `syswow64` empty. Now: up in 13 to 14 s, `syswow64` with 878 files, a
  32-bit program runs, and every Windows process of the session has the ordinary `WINEDLLOVERRIDES`.
- GE-Proton with its Mono, the start killed at 13 points between 0.15 and 13 s (all of it, or fumarole alone) and started
  again: each time the same system files and registry keys as a prefix made in one go, and a save put there in
  between is read by a 32-bit program.
- `prefix_update_test` stops a stand-in for Wine at each step, and covers a prefix an earlier fumarole left half made.

## Tests that failed on the Mac

- `steam_library`: the test's game is a Windows build, and `SteamLibraries::keeps` says a Mac's Steam keeps none, so it goes
  to `MadeUp (windows)` and Steam gets no manifest of it. That is right, and all the failures follow from it: with no
  manifest there is nothing of a running Steam's to refuse. That no Steam is installed there plays no part; the test makes its
  own. The test now names the system whose Steam it is, and checks a Mac's too: uninstalling the Windows
  build leaves the game Steam has beside it, and a Mac build a running Steam has is refused.
- `steam_only`: `launch/wine_launch.cpp:resolve_install_path` kept the spelling it was asked for when the folder opens
  either way. It now gives the folder's own. The tests that touch files pass on a folder that ignores case (a tmpfs with
  `casefold`).
- `made_programs`: the test's script used GNU's `stat -c`; macOS has `stat -f`.

Shown on the M2 Mac with 05b1a95 and GE-Proton11-12-macos-14, on a copy of the player's prefix: `prefix-x86_64` was made in
33 s with 861 files in `syswow64`; one left half made, two ways, was completed in 11 to 12 s; the save files stayed the
same through every step; LIMBO draws from it. `steam_only`, `made_programs` and `prefix_user` pass. `steam_library`
stopped only 5 to 8 moves there, its steps being fixed at 6 ms; they now follow from how long a whole move takes.

2026-12-25: the rules moved to Lucent's `wine_prefix` (9afe3ff), so openSU keeps them in its own prefixes with
the same code. `prefix_user_test` runs on it unchanged.
