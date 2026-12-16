# Keys from wine_run stop reaching the game inside Gamescope

Status: open.

Reported 2026-12-16 (Fedora, through the fedora session, from the re-mod-loader runs on Devil May
Cry 5, 601150): `wine_run --press-keys Return space KP_Enter` closed DMC5's boot popup at 11:12,
but from about 12:00 the same keys at 100 s and later never reached the game; the popup stayed
40-110 s after the presses while the game kept drawing, with and without a mod loader. Those runs
came after the prefix and display changes (4175557, 976e120), so the injection may target the
wrong display or Gamescope instance.

Wanted: keys reach the game window, and a key sequence with real delays between keys, so a test
can walk menus. Proof: DMC5 from its title into Options > Game by timed keys, frame captured,
`dinput8=b` kept.
