---
id: 2
title: Pass SteamStub's steamclient signature check with a hooked genuine DLL shell
status: in-progress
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
   The Steamworks Redist app (**appid 1007**) ships the complete, version-matched trio
   (`steamclient64.dll` + `tier0_s64.dll` + `vstdlib_s64.dll`, and the 32-bit set), and its
   `steamclient64.dll` carries the `"VLV"` marker the DRM needs. So sourcing is `fumarole install
   1007` through the existing depot downloader — no Steam client-update protocol. `launch` provisions
   it on demand and points `ActiveProcess\SteamClientDll64`/`SteamClientDll` at the installed trio.
2. **Get fumarole's hook into the process before the DRM runs, by injecting it into the suspended
   game.** `AppInit_DLLs` was the first idea, but Fedora's wine-staging 11.23 does not honour it:
   its `user32.dll` carries no `AppInit` string and a probe DLL named in `AppInit_DLLs`
   (`LoadAppInit_DLLs`=1, `RequireSigned`=0) never loads. Instead the launcher, built at the game's
   own bitness (`fumarole-launch64.exe` for a 64-bit stub game — hence the two launchers), starts
   the game with `CREATE_SUSPENDED` and injects fumarole's steamclient with
   `VirtualAllocEx`+`WriteProcessMemory`+`CreateRemoteThread(LoadLibraryW)`. Proven under Wine: the
   injected DLL's `DllMain(DLL_PROCESS_ATTACH)` runs before the exe entry point. That `DllMain`
   calls `install_drm_shim`, which `LoadLibraryExW`s the genuine `steamclient64.dll` with
   `LOAD_WITH_ALTERED_SEARCH_PATH` (so Wine finds its `tier0_s64`/`vstdlib_s64` beside it — plain
   `LoadLibraryW` fails 126) and inline-detours its `CreateInterface` to fumarole's. Loading the
   genuine trio and patching from inside `DllMain`, under the loader lock, works under Wine and
   spawns no `steam.exe`/steamwebhelper (proven). One hooked `CreateInterface` then serves both the
   DRM's self-check call and the game's `steam_api`, all backed by fumarole. The game folder is
   untouched. Cross-run: the mechanism needs only `CreateRemoteThread`, which every Wine/Proton
   runner supports, not a Wine-specific feature.
3. **Keep the real engine inert.** Confirm the real DLL's `DllMain`/early load under Wine does no
   work that needs a master (no hang, no required IPC). If it does, neutralise only what runs before
   `CreateInterface`. This is the first risk to prove.

## Phases

- **P1 — de-risk the load. Done 2026-12-16.** A clang-cl probe under Wine LoadLibrary'd appid
  1007's genuine `steamclient64.dll` with its `tier0_s64`/`vstdlib_s64` beside it: it mapped, exposed
  `CreateInterface`, and spawned no `steam.exe`/steamwebhelper and did not hang. That the inline
  `CreateInterface` detour leaves the DRM self-check passing (the check reads the on-disk signature
  and loaded headers, never `.text`) is proven end to end in P4.
- **P2 — injection into the suspended game. Mechanism proven 2026-12-16.** `AppInit_DLLs` is not
  honoured by this Wine (see Piece 2), so the same-bitness launcher starts the game suspended and
  injects fumarole's steamclient with `CreateRemoteThread(LoadLibraryW)`. A scratch probe showed the
  injected `DllMain` runs before the exe entry, loads the genuine trio with
  `LOAD_WITH_ALTERED_SEARCH_PATH`, finds `CreateInterface`, patches it, and spawns no steamwebhelper.
  Remaining: wire the shell-mode path into `fumarole-launch` (CREATE_SUSPENDED + inject) and build
  the second launcher. Done when DMC5 is driven end to end in P4.
- **P3 — sourcing.** `launch` installs appid 1007 on demand (existing depot downloader) and points
  the `ActiveProcess` registry at its trio, 64- and 32-bit.
- **P4 — prove it.** Devil May Cry 5 reaches its title screen under
  `wine_run 601150 --no-cloud-upload --keep local`, backed entirely by fumarole, no steamwebhelper.
  Then a non-stub game (e.g. Vampire Survivors) still boots, to show the shell path is general and
  did not regress the direct path.

## Not this

- Not an in-memory destub or any edit to the game exe: the DRM must run and pass.
- Not running Valve's client as the master, and never steamwebhelper or the Steam UI.
- Not committing Valve's `steamclient64.dll`; it is provisioned at runtime like game data.
