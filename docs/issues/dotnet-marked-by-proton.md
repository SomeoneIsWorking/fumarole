---
id: 33
title: A game that needs a newer .NET Framework opens on a question to install it
status: resolved
symptom: "To run this application, you first must install one of the following versions of the .NET Framework: .NETFramework,Version=v4.5"
state_items: ""
tags: launch, redistributables, dotnet, wine
created: 2026-12-24
updated: 2026-12-24
---

# A game that needs a newer .NET Framework opens on a question to install it

Seen 2026-12-24 on Fedora: Celeste (504230) under GE-Proton11-19, in a copy of the shared prefix. The .NET shim's
question shows instead of the game. It is not the game's move to another library: the prefix's backup of 2026-12-23
has the same registry.

Cause: `launcher/install_scripts.cpp:run_script` took a .NET entry of 4.5 or later as done when its `HasRunKey` was
there. A Proton runner's `wine.inf` writes that key for every .NET version, for wine-mono, each time it updates the
prefix. This prefix has Microsoft's .NET 4.0 in place of wine-mono, and an update on Dec 5 wrote the key of 4.6.2, so
its installer never ran.

Fix: beside Microsoft's runtime a later version counts by the `Release` its own installer registers
(`dotnet_on_wine.h:dotnet_missing`), before its script runs and after.

Shown 2026-12-24 in a hidden run of openSU on a copy of the prefix: the 4.6.2 installer runs once, for some minutes, and
Celeste comes to its title screen.
