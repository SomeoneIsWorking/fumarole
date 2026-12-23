---
id: 25
title: A game does not start when a newer version of its redistributable is installed already
status: resolved
symptom: "failed with exit code 1638, then a redistributable did not install; not starting the game"
state_items: ""
tags: launch, redistributables, vcredist
created: 2026-12-23
updated: 2026-12-23
---

# A game does not start when a newer version of its redistributable is installed already

Seen 2026-12-23 on Fedora: Hello Neighbor (521890) under GE-Proton11-19, in a copy of the shared
prefix. Its script runs Visual C++ 2015, whose installer ends with 1638 because a later 2015-2022
runtime, which replaces it, is there. The launcher stopped the launch.

Cause: `launcher/install_scripts.cpp:run_process` took only 0, 1641 and 3010 as installed. 1638
("another version of this product is already installed") now counts too, in
`launcher/installer_status.h`, which `installer_status_test` checks. The script's `HasRunKey` is then
written, so the installer does not run again at the next launch.

Checked beside it:

- The redistributables' `.cmd` files hide no status: they turn 3010 into 0 and pass every other on,
  as this 1638 shows.
- `fumarole launch` did not lose the status. openSU's "is over: ... fumarole ended 0" is the shared
  session's `fumarole prefix stop`; `launch` returns Wine's 1 once its exit sync ends well.
