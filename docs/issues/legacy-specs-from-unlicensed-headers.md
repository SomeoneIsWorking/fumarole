---
id: 12
title: The old interface tables rested on open-steamworks, an unlicensed copy of Valve's headers
status: resolved
symptom: legacy_sdk_specs.h's slot order came from open-steamworks' declarations, a source with no licence
state_items: "Interface versions the installed games ask for"
tags: steamclient, interfaces, licence
created: 2026-12-16
updated: 2026-12-16
---

# The old interface tables rested on open-steamworks, an unlicensed copy of Valve's headers

Raised 2026-12-16 by openSU's coordinator (Fedora) after the interface scan: check open-steamworks'
licence through `gh api`; if it is not permissive, keep only the slot order that something else
proves, rewrite anything copied from it, and record the finding in prior-art.

Licence: none. `gh api repos/SteamRE/open-steamworks` reports no licence, the tree at
`f65c0439bf06981285da1e7639de82cd760755b7` has no LICENSE or COPYING file, and its headers' notice
says the project claims no ownership and the content is Copyright Valve Corporation. It counts as
evidence only.

What rested on it: the slot order of the 2010-2013 versions in `legacy_sdk_specs.h` (Dust's set,
Zuma's Revenge's `SteamClient008` set, Gatling Gears', Guacamelee!'s and Borderlands 2's), the two
slots `SteamUser017` and `SteamUtils006` append, and `SteamContentServer002`. Only some slots had a
game decompile behind them (Dust's calls, `SteamClient008` and `SteamClient015` from Zuma's Revenge
and Guacamelee!, Escape Goat's `SteamUtils006` calls).

Fixed: `legacy_sdk_specs.h` is now generated from Valve's 32-bit `steamclient.dll` (Steamworks SDK
Redist, appid 1007) by `tools/fumarole_tools/adapter_specs.py`; `docs/steamclient.md` says how.
Every slot is named only where Valve's adapter shares its forwarding function or inner method with a
flat-API-verified version, and its words come from the adapter's code. Unnamed slots are stubs.

Against the old tables, Valve's binary showed:

- `SteamClient015` slots 27-29 fetch AppList, Music and MusicRemote (the old table had Inventory,
  Video and AppList there) and the version has 30 slots, not 32. `SteamClient014` has 29, not 34.
- `STEAMUSERSTATS_INTERFACE_VERSION006` has 28 slots in the order of the flat names
  (`GetStatFloat`, `GetStatInt32`, ...); the old table held 34 with repeated overload names.
- `EnumerateUserSharedWorkshopFiles` in `STEAMREMOTESTORAGE_INTERFACE_VERSION008` and 010 pops 5
  words, not 6.
- `STEAMREMOTESTORAGE_INTERFACE_VERSION011` has 52 slots (it was served as the 20 that 010 and 012
  share), `STEAMUGC_INTERFACE_VERSION002` 31 (was 15), `STEAMAPPS_INTERFACE_VERSION006` 23 (was 22),
  `SteamClient012` 27 (was 25); `STEAMREMOTESTORAGE_INTERFACE_VERSION013` and
  `STEAMUGC_INTERFACE_VERSION008` now have x86 words.
- Valve has no adapter for `SteamContentServer002`, so it is no longer served and
  `interface_scan.py` does not count it as a gap.
- Retired methods Valve stubs (`BIsCybercafe`, `GetCSERIPPort`, `GetUserRestrictions`, the
  `SteamClient008` MasterServerUpdater getter) and calls it reshapes (`ShowGamepadTextInput` with
  four arguments) are `Slot<N>` stubs. None of them was served before.
- 8 slots have no words in Valve's code (tail jumps to inner methods no other adapter calls):
  `SteamMatchMakingServers001` 6-11, `SteamMasterServerUpdater001` 4, `SteamUser012` 9. On x86 a
  call to one stops the game by name.

Checks: `steamclient_vtable_check.exe` builds all 117 versions on x86 and x64; `interface_scan.py`
reports 0 games with gaps.

Proof (Fedora, wine-staging 11.23, scratch `FUMAROLE_DATA_DIR`, cloud upload off): Zuma's Revenge
(3620, `SteamClient008` set), run `20261216-142407`: every interface served, no `unknown interface
version`, frame on its title screen ("Click to continue"). Dust: An Elysian Tail (236090, 2012
set), run `20261216-142540`: signs in, the ticket and user stats come from Steam, frame on its
title screen ("Press Any Key to Begin").
