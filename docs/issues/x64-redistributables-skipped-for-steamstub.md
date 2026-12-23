---
id: 26
title: The 64-bit launcher skips every 64-bit redistributable and still marks it installed
status: resolved
symptom: a SteamStub game's launch log names the x86 entry of a Visual C++ script and never the x64 one
state_items: "SteamStub-wrapped games (strong mode)"
tags: launch, redistributables, steamstub
created: 2026-12-23
updated: 2026-12-23
---

# The 64-bit launcher skips every 64-bit redistributable and still marks it installed

Seen 2026-12-23 on Fedora with Devil May Cry 5 in a new prefix: Visual C++ 2017's script ran its x86
entry only.

Cause: `launcher/windows_host.cpp:is_64bit_windows` asked only whether the process runs under WOW64.
`fumarole-launch64.exe`, which starts SteamStub games, does not, so it took Windows for a 32-bit one
and left out every entry with `Is64BitWindows` 1. The entries share one `HasRunKey`, which was then
written, so no later launch installed them either.

Fix: a 64-bit process answers yes. `dotnet_on_wine.cpp:delete_placeholder_mscoree` counted on the
32-bit launcher too: the 64-bit one now reaches the other directory as `syswow64`.

A prefix the old launcher marked keeps its key, and lacks Microsoft's x64 runtime of that year until
the key under `Software\Valve\Steam\Apps\CommonRedist` is removed. Wine's own runtime DLLs stand in.
