# Keys from wine_run stop reaching the game inside Gamescope

Status: does not reproduce on HEAD (2026-12-16); timed key steps added.

Reported 2026-12-16 (Fedora, through the fedora session, from the re-mod-loader runs on Devil May
Cry 5, 601150): `wine_run --press-keys Return space KP_Enter` closed DMC5's boot popup at 11:12,
but from about 12:00 the same keys at 100 s and later never reached the game; the popup stayed
40-110 s after the presses while the game kept drawing, with and without a mod loader. Those runs
came after the prefix and display changes (4175557, 976e120), so the injection may target the
wrong display or Gamescope instance.

Wanted: keys reach the game window, and a key sequence with real delays between keys, so a test
can walk menus. Proof: DMC5 from its title into Options > Game by timed keys, frame captured,
`dinput8=b` kept.

## Findings

On HEAD (bd7c3d9) the keys reach DMC5. A run with Return at 80 s (`wine_run 601150 --seconds 95`,
`dinput8=b`) took the title's PRESS ANY BUTTON to the main menu; probed during the run,
Gamescope's child display (`:2`, not the desktop's `:0`) holds one window, "Devil May Cry 5" of
`DevilMayCry5.exe`, which has both the X focus and `GAMESCOPE_FOCUSED_WINDOW`; Wine runs as an X11
client of Gamescope's Xwayland (the run empties `WAYLAND_DISPLAY`), so XTEST keys on that display
are the game's input path. Why the noon runs missed is not known: the injection code and its
display choice are the same as at 11:12. Keys are now held 0.1 s (`keydown`, `keyup`) instead of
xdotool's instant press and release, so a game polling once per frame cannot miss one; that the
instant press was the cause is not shown.

`--press-keys` and `--press-at` are replaced by `--keys`, timed steps (`docs/steamclient.md`).
Proof: `--keys 80 Return 3 frame Down 1 Down 1 frame Return 3 frame Return 3 frame` shows the
main menu, Options highlighted, the Options list and Game Options. Frames in the gitignored
`env-assets/proof/wine-run-keys/` on the Fedora machine.
