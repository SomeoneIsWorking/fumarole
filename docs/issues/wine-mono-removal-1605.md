# A new prefix's .NET 4.0 install stops on wine-mono removal error 1605

Status: fixed 2026-12-05. Cause: `launcher/dotnet_on_wine.cpp` `remove_wine_mono` listed the
products once, then removed each; removing the first (`{C6477445…}`) also removed the second
(`{0591009C…}`), so its removal failed with 1605. A product no longer installed is now skipped,
and the removal fails if any wine-mono product is left. Fedora, GE-Proton11-16 with a new
prefix holding wine-mono 10.4.1 from its MSI (the same two products): HEAD stopped with 1605. With
the fix it logged `{0591009C…} already removed with another`, installed .NET 4.0 and XNA, and the
frame showed Dust's title screen.

Reported 2026-12-05 by dxmt-mac (Mac, fumarole bc0d68a, runner -4, a new data dir with no
prefix, Dust 236090). Wine installed wine-mono from the machine's cache
(`~/.cache/wine/wine-mono-10.4.1-x86.msi`; the runner ships none). Before the .NET 4.0
installer, `fumarole-launch` removed wine-mono's MSI products:

    removing wine-mono product {C6477445-52D3-59D1-8F55-F34D8490D631}
    removing wine-mono product {0591009C-75D7-5F33-B5DF-4F47111155EC}
    cannot remove wine-mono product {0591009C-…} (error 1605)
    a redistributable did not install; not starting the game

1605 is `ERROR_UNKNOWN_PRODUCT`. Expected: a product already gone counts as removed, .NET 4.0
installs, and the game starts.
