---
id: 1
title: SteamStub refuses Devil May Cry 5 with "Application load error 3:0000065432"
status: resolved
symptom: DMC5 signs in then shows SteamStub's "Application load error 3" instead of its title screen
state_items: ""
tags: steamclient, steamstub, drm, wine
created: 2026-12-16
updated: 2026-12-16
---

# SteamStub refuses Devil May Cry 5 with "Application load error 3:0000065432"

SteamStub's strong mode cryptographically verifies that the steamclient DLL loaded in the game's
process is Valve's own signed binary. fumarole's substitute DLL cannot carry Valve's signature, so
the check fails before any interface is created. Serving more interfaces or a different ticket does
not reach it. This is a wall for every SteamStub game in this mode, not a Devil May Cry 5 detail.

## Symptom

Fedora 2026-12-16, wine-staging 11.23, `wine_run 601150 --seconds 150 --no-cloud-upload --keep
local --dll-overrides dinput8=b` (REFramework in the game folder left out; the folder is not
changed). The steamclient signs in and answers the user stats, then the frame is SteamStub's error
box "Application load error 3:0000065432". Expected: DMC5's title screen.

The log stops after `interface SteamClient014`: it reaches the sign-in and the user-stats answer
but never creates a steam pipe, never asks for `SteamUtils007`/`SteamUser017`/the app-ticket
interface, and never fetches an ownership ticket. So the DRM bails before the first pipe, not at a
missing interface.

## Root cause

The entry point sits in a SteamStub `.bind` section (Variant 3.1 x64; entry `0x148475310`, `.bind`
VA `0x148475000`, file offset `0x08243c00`, size `0x39248`). The stub decrypts an embedded
`SteamDRMP.dll` and runs its ownership check before the game's own entry.

Decrypting the payload (own decryptor; Steamless's format notes used only as reference) and
decompiling it (`SteamDRMP.dll`, in `env-assets/ghidra` once moved out of scratch) shows the
ownership check `FUN_1800041f0`:

1. loads the DLL named by `HKCU\Software\Valve\Steam\ActiveProcess\SteamClientDll64`;
2. **before creating any steam pipe**, calls `FUN_180004040` on that module. This fails for
   fumarole and returns code `0x33` — the `'3'` in "Application load error 3".

`FUN_180004040` → `FUN_180007690`/`FUN_1800071c0` requires the module file to carry Valve's marker
and signature:

- a `"VLV\0"` magic (`0x564c56`) at file offset `0x40` and a version `1` at `0x44`;
- after zeroing the PE checksum and the certificate data-directory fields, an AES-table hash of the
  normalised image verified against a list of embedded public keys.

The DRM flags are `0x6` = `NoModuleVerification | NoEncryption`. `NoModuleVerification` only skips a
second, outer copy of this check in the caller; the copy inside the ownership check is ungated, and
`NoOwnershipCheck` (`0x10`) is not set.

### Byte evidence

- Genuine Steam `steamclient64.dll` (from a Steam install under `compatdata`), offset `0x40`:
  `56 4c 56 00 01 00 00 00 ...` ("VLV", version 1, then the signature blob).
- fumarole's `fumarole-steamclient64.dll`, offset `0x40`: the ordinary MS-DOS stub
  (`0e 1f ba 0e ...`). No marker.
- A game's bundled Steamworks SDK redistributable `steamclient64.dll` (e.g. Sackboy's copy): the
  ordinary DOS stub, no marker.
- **But appid 1007's "Steamworks SDK Redist" `steamclient64.dll` does carry the marker:** offset
  `0x40` is `56 4c 56 00 01 00 00 00` ("VLV", version 1, then the signature). This is the binary
  fumarole provisions and loads for the shell (see Resolution).

So fumarole's own substitute cannot satisfy the check, but Valve's genuine binary from appid 1007
can — fumarole loads that and answers through it.

## Resolution (2026-12-16)

Resolved by the signed-shell plan ([plan](../plans/steamstub-signed-shell.md)), not by patching the
DRM. The launcher provisions appid 1007's genuine signed trio, points `ActiveProcess` at it, starts
the game suspended and injects fumarole's steamclient, whose `DllMain` loads the genuine
`steamclient64.dll` and inline-detours its `CreateInterface` to fumarole before the DRM runs. The
signature check passes (error 3 gone); the DRM then asked for `SteamUser017`, whose absence became
"Application load error 6", fixed by serving it. The DRM fetches its ownership ticket
(`GetAppOwnershipTicketData -> 184 bytes`) and the game initialises Steam fully through fumarole.
DMC5 still crashes afterward in its own D3D12 engine init under plain wine-staging — a runner issue,
tracked separately, not this DRM wall.

## What this is not

Serving `SteamClient014` was necessary (the DRM asks for it) but is not sufficient. The ownership
ticket is also not the blocker: fumarole relays the genuine Valve-signed ticket from the real CM
(`CMsgClientGetAppOwnershipTicket`), and the DRM's own ticket RSA check (`FUN_180002140`, a DER
parse, plus `FUN_180001850`, SHA-1) would pass it — but that code is never reached.

## Ways past it (a design decision, not yet taken)

Both are large and title-neutral; neither touches the game folder:

1. **In-memory destub at launch.** After the exe maps, redirect its entry from the `.bind` stub to
   the original entry point (OEP `0x4492134` for this build; read per-exe from the decoded header),
   the same transform Steamless does on disk, done in memory so the on-disk exe is unchanged. The
   DRM then never runs and the game uses the normal `steam_api64 -> steamclient -> fumarole` path
   that already works. Defeats a DRM check; a decision for the user.
2. **Be the Steam IPC host, not the steamclient.** Load Valve's real signed `steamclient64.dll`
   (passes the check) and have fumarole stand in for `steam.exe`'s local IPC server that the real
   client connects to. Much larger: fumarole would host the whole local Steam IPC, feeding it from
   its CM connection.

## REFramework aside

With REFramework in the game folder, the game instead crashes inside Wine's `d3d12.dll`, called
from the plugin `reframework/plugins/sssiyan.dll` while it hooks Direct3D 12 (its own
`re2_framework_log.txt`). That is the mod loader's problem, not fumarole's, and is moot while the
DRM blocks boot.
