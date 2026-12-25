# Games with Custom Executable Generation start only with a program made for their prefix

Status: fixed 2026-12-25 for 35130 on Fedora, shown in a level; no other marked game tried

Lara Croft and the Guardian of Light (35130, Fedora, wine-staging 11.23), installed by Steam, signed in through fumarole,
found its licence and ended by itself with status 0, without a window. Expected: it opens its window.

## Cause

Steam completes the program for one Windows folder, and the one on disk was made for the folder in the game's Proton prefix.
Proven 2026-12-25 on `lcgol.exe` (addresses are its own):

- After `SteamAPI_Init` the game opens `C:\windows\` and takes the MD5 of the folder's file index
  (`GetFileInformationByHandle`, 64-bit little-endian, 0x7dfe16). Under Wine the index is the host's inode.
- That is XORed with 16 bytes at 0x96139c, mixed with checksums of the program's own code, and the MD5 of all of it is compared with 16
  bytes at 0x917920. Another value ends in `ExitProcess(0)` with the made-up return address `0x8000dead`.
- The check run by itself accepts the inode of the `windows` folder in Steam's prefix for the installed program, all 16 bytes,
  and no other folder's; for a program made for a second prefix, that prefix's alone.

The start check over shared memory is a separate thing, which the launcher answers (`docs/launch.md`, Start check).

## How Steam makes the program

Read in Valve's `steamclient.dll` and seen in its log (`logs/custom_log.txt`), 2026-12-25:

- Three resources tell a program's state: `STEAM_GUIDD`, `STEAM_SPLIT_GUID` and `STEAM_MINSTANCE`. The last is zero in the
  depot's program and afterwards the name of the file Steam sent.
- The depot's program is no whole one: of 7.8 MB, 1.9 MB in 570 places are missing, whole pages of code among them. So a game
  fumarole installed does not start either until its program is made.
- `IClientUser::RequestCustomBinaries(app, force, launch, &files)` begins it, for a signed-in user, an app whose manifest says fully
  installed, and the files the manifest's `checkguid` block names. No `steam.exe` is needed.
- The request carries the three resources and the program's path. Steam answers with a module for the Steam Service
  (`bin/SteamService.dll`, which the library loads into its own process) to run. The module looks at `C:\windows`, the
  drives, `system32` and the Steam folder the registry names, and its answer of about 22 KB goes to Steam. Then Steam sends the missing
  parts, and the library merges them into the program. The module's job ends with callback 0xf9079 (result, app).
- What stopped it, one after the other: no service library (Steam's result 55); a service of another version than the
  library (`Fencepost deserialize mismatch`, result 2), as app 1007 alone gives; the registry naming another folder than the
  library's (result 2). The last is concluded from the one change between the runs.
- The library waits 100 s for the module (then result 55). The module opens Steam's folder by its file index from the root of its
  volume, and Wine's `file_id_to_unix_file_name` looks for an index folder by folder from there. With Steam's folder on Z: that
  was all of the player's home: 53 s at one place, over 100 s one folder deeper. On C: it takes 1 ms.
- `InvalidateCredentials`, `DestroyCachedCredentials` and `SetLoginInformation` of the same interface end the sign-in at Steam,
  so the program never calls them.

## What fumarole does

`docs/launch.md`, Programs Steam makes: Valve's own library makes the program for fumarole's prefix, and it is made again when the
prefix or the build changes. Not done, on purpose: another file index shown to the game, or the program changed.

App info marks a file in 21 of the 997 owned apps seen (`config/checkguid`, or `config/checkguids` with `;` between names);
`config/cegpublickey` alone does not decide it. Only the file itself shows whether this build still asks. Only 35130 was
tried. A name without its folder (`borderlands2.exe`) is looked for in the whole install; whether Steam wants it with the
folder in `checkguid`, as it is written then, is assumed.

## Evidence

- 2026-12-25, first real `fumarole launch 35130` from nothing, Steam's folder still on Z:: Valve's files and the depot's program
  fetched, signed in, then result 55 after 100 s and exit 76. The folder is on C: since.
- 2026-12-25, the same launch with the folder on C:, from nothing, in a hidden Gamescope: made in 42 s (31 s of it Steam's), Setup window,
  and after Return in it the game's 1280x720 window with the age rating, the warning and the publisher screen in 3D. The start check
  was answered, the licence, achievements and cloud save read. Steam's install stayed byte-identical.
- A second `launch --json` made nothing and took 3.5 s.

- 2026-12-25, plain `launch` with the kept program and no key pressed: title screen, up for 3 minutes; Return in "Single player" opened the
  level list with the cloud save's progress; "Exit game" ended it with 173 (`ExitProcess(0x8000dead)`) and the exit sync ran. That is the exit of a
  refused check, not of the menu: the program made anew ends with 0 there.
- 2026-12-25, plain `launch --make-program` that made the program anew with Steam's folder kept: made in 44 s, window 54 s and title
  76 s after the start (Wine's log on; at most 45 s with a kept program). "Continue" loaded Spider Tomb (`alc_3_st_entrance`, whose loader ends the game when
  0x53a410 refuses); it ran for 2 minutes with Lara walking, until the pause menu. "Exit Game" there and in the title menu ended it with 0,
  and the exit sync ran. Nothing in Steam's install was written.

## Checks inside the game

The first of those runs ended by itself with status 0 a few seconds after key presses. "Exit game" asks first, so no menu did it. The program holds 48 places that ask for a folder's file index, of three kinds, each checked against 16 bytes of its own:

| Folder | Read from | With the first made program | Made with the folder kept |
|---|---|---|---|
| `C:\windows` | `GetWindowsDirectoryW` | accepted | 4 of 4 accept |
| `C:\windows\system32` | `GetSystemDirectoryW` | accepted | 9 of 18 accept, 9 unanswered |
| `bin`, `config` and `logs` in Steam's folder | `HKLM\Software\Valve\Steam`, `InstallPath` | refused: the folder was removed after the making | 14 of 25 accept, 11 unanswered |

A refusal ends in `exit(0)` or in `ExitProcess(0x8000dead)`, at once or in the check itself. One (0x53a410) is asked when the levels `alc_2_cy_east` and
`alc_3_st_entrance` load. Run by itself it accepts one index, 200021724, which lies between those of files made just before and just
after the making: the removed folder's. Which check ended that run is not known.

So Steam's folder in the prefix is kept, its files removed, the launcher keeps `InstallPath` on it, and a program fits only while all
these folders are the ones it was made with.

The last column is each check run by itself in an emulator, with the prefix's own indexes; another index made every accepting one
refuse. The unanswered ones do not answer yes or no: they work out the address of the function to run, and in the emulator none gives a
usable one, with the right index or another, those of `system32` included. Why is not known, so they are not shown to accept.

In the program's file only 0x901500 (`C:\windows`, asked at every start), 0x53a410 (`config`, asked by those two levels) and 0x729230
(`C:\windows`) are referred to. Others may be reached by a computed address, as the exit itself is.

## Not shown

The other levels, `alc_2_cy_east` among them, the unanswered checks, and any other marked game.
