---
id: 2
title: Pass SteamStub's steamclient signature check with a hooked genuine DLL shell
status: planned
created: 2026-12-16
---

# Pass SteamStub's steamclient signature check with a hooked genuine DLL shell

## The request

The user, 2026-12-16 (Fedora, through the fumarole session): make SteamStub strong-mode games such
as Devil May Cry 5 work through fumarole. Not by stopping the DRM from running. fumarole is meant to
be "Steam without steamwebhelper" — Steam on every device (as openSU does) without the Steam desktop
app and its CEF web helper, which does not sit well with Wine. So it is fine to borrow Valve's own
signed `steamclient64.dll`, but not to run the whole Steam client as the master or keep
steamwebhelper. Use judgement and make it work.

## Why it is needed

SteamStub's ownership check loads the DLL named by `ActiveProcess\SteamClientDll64` and, before any
pipe, verifies it carries Valve's `"VLV"` marker and signature at file offset `0x40`. fumarole's own
`steamclient64.dll` cannot carry Valve's signature, so the check fails with "Application load
error 3" and the game never boots ([issue](../issues/steamstub-load-error-3.md)). Serving more
interfaces cannot reach past it.

## Design

The DRM's self-check (`FUN_180004040` in the decrypted `SteamDRMP.dll`) only looks at two things:

- the Valve signature over the DLL's **on-disk file** (checksum and certificate directory zeroed
  first), and
- a `memcmp` of the **loaded image's headers** against that file's headers, up to
  `e_lfanew + 0x130` (DOS header through the section table — never into `.text`).

So a genuine signed `steamclient64.dll` loaded normally passes both, and an **inline detour on its
`CreateInterface`** (a patch in `.text`) is invisible to the check. Right after the self-check the
DRM calls `CreateInterface`; the detour returns fumarole's own interface vtables, exactly the ones
fumarole serves today. fumarole's genuine Valve-signed ownership ticket (relayed from the CM) then
satisfies the DRM's own ticket RSA check, and the game boots with fumarole as the backend. The real
engine never initialises a pipe or connects anywhere — it is only a signature-bearing shell.

`GetModuleHandleExA(FROM_ADDRESS, CreateInterface)` inside the self-check must still resolve to the
real module, so the detour is **inline** (patch the bytes at the real `CreateInterface`), not an
export-table or IAT swap that would move the address into fumarole's module and make the check read
fumarole's unsigned file.

### Pieces

1. **Source the genuine signed `steamclient64.dll` and its runtime at launch.** It is Valve's
   binary, never committed, and it does not load alone: it imports `tier0_s64.dll` and
   `vstdlib_s64.dll` (proven by its import table; LoadLibrary fails with error 126 without them).
   These three are Steam's Windows *client* runtime, not any game depot, and are not present on a
   Linux/Proton host. So fumarole must fetch Steam's Windows client package
   (`steam_client_win32`/`win64`) from Valve's client-update service over the CM (hosts from
   `ClientGetClientUpdateHosts`, LZMA-compressed payloads), place the trio in the prefix, and point
   `ActiveProcess\SteamClientDll64`/`SteamClientDll` at it. The genuine DLL carries the `"VLV"`
   marker and signature the DRM needs; `tier0`/`vstdlib` only need to be found on the load path.
   Where the host already has a Windows Steam client, copy from it instead of fetching.
2. **Get fumarole's hook into the process before the DRM runs, via `AppInit_DLLs`.** The launcher
   is 32-bit and the game may be 64-bit, so runtime injection would cross WOW64. Instead set the
   prefix's `AppInit_DLLs`/`LoadAppInit_DLLs` (per bitness: HKLM `Software` and `Wow6432Node`), which
   Wine honours: `user32`'s init loads fumarole's hook DLL during process start, before the exe entry
   point where SteamStub runs. The hook arms a loader-notify (or hooks `LdrLoadDll`) and, when the
   genuine `steamclient64.dll` maps, inline-detours its `CreateInterface` (and
   `CreateInterfaceInternal` if present) to fumarole's dispatch. One hooked `CreateInterface` then
   serves both the DRM's self-check call and the game's `steam_api`, all backed by fumarole. The game
   folder is untouched.
3. **Keep the real engine inert.** Confirm the real DLL's `DllMain`/early load under Wine does no
   work that needs a master (no hang, no required IPC). If it does, neutralise only what runs before
   `CreateInterface`. This is the first risk to prove.

## Phases

- **P1 — de-risk the load.** Prove that a genuine signed `steamclient64.dll` loads in a Wine process
  far enough to reach `CreateInterface`, with no master, without hanging, and without spawning
  steam.exe/steamwebhelper; and that an inline detour on `CreateInterface` leaves the DRM self-check
  passing (`FUN_180004040` returns true). One headless check, not the game yet.
- **P2 — injection via `AppInit_DLLs`.** The prefix's `AppInit_DLLs` loads fumarole's hook DLL into
  the game process before the exe entry runs; it inline-detours the genuine DLL's `CreateInterface`.
  Confirm Wine honours it per bitness, without touching the game folder.
- **P3 — sourcing (gates P1's load proof).** Fetch Steam's Windows client runtime trio
  (`steamclient64.dll` + `tier0_s64.dll` + `vstdlib_s64.dll`, and the 32-bit set) from Valve's
  client-update service over the CM, or copy from a host Windows Steam client when present; place
  them in the prefix and set the registry path. Until the trio is on disk the genuine DLL cannot
  even map, so this precedes finishing P1.
- **P4 — prove it.** Devil May Cry 5 reaches its title screen under
  `wine_run 601150 --no-cloud-upload --keep local`, backed entirely by fumarole, no steamwebhelper.
  Then a non-stub game (e.g. Vampire Survivors) still boots, to show the shell path is general and
  did not regress the direct path.

## Not this

- Not an in-memory destub or any edit to the game exe: the DRM must run and pass.
- Not running Valve's client as the master, and never steamwebhelper or the Steam UI.
- Not committing Valve's `steamclient64.dll`; it is provisioned at runtime like game data.
