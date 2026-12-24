---
id: 34
title: A game's configuration tool is not among its launch options
status: resolved
symptom: Binary Domain says "Configuration file not found, please run the configuration tool", and nothing offers that tool
created: 2026-12-24
updated: 2026-12-24
---

# A game's configuration tool is not among its launch options

Found 2026-12-24 on Fedora: Binary Domain (203750) needs its configuration tool run once before it starts. Its app info
has the tool as a second entry, "Configure Binary Domain", with no type.

Cause: `launch_option.cpp:offered_launch_options` kept only the `default` and `optionN` entries.

Fix: it also offers an untyped entry that has a description and starts another program than the game's own, after the
game. `tests/launch_option_test.cpp` covers the choice. Of the 57 installs on Fedora only Binary Domain gained one.
