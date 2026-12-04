# wine-mono cannot be removed from a prefix that older Proton builds set up

Status: open.

Reported 2026-12-04 by the Mac's coordinator (Mac, Painted Wall's GE-Proton11-12-macos-x86_64,
shared prefix made by Painted Wall's earlier launches), Dust (236090) at d1e2e7a:

    install script ...\_CommonRedist\DotNet\4.0\installscript.vdf: 4.0
    removing wine-mono product {C6477445-52D3-59D1-8F55-F34D8490D631}
    removing wine-mono product {0591009C-75D7-5F33-B5DF-4F47111155EC}
    cannot remove wine-mono product {0591009C-75D7-5F33-B5DF-4F47111155EC} (error 87)
    a redistributable did not install; not starting the game

Reproduced on Fedora 2026-12-04 on a copy of Steam's `compatdata/0` prefix, which holds the same
product: `Wine Mono Windows Support` 10.4.1 from GE-Proton10-34, left registered beside the newer
one when later Protons updated the prefix. With its cached package
(`C:\windows\Installer\d2b1.msi`) present it uninstalls; without it (and with GE-Proton10-34 gone,
its install source) MSI cannot, and the product keeps the `NET Framework Setup\NDP\v4` keys that
make the .NET 4 installer skip itself. The printed error number was `GetLastError`, not MSI's
answer.

The same copy shows a second failure: in a prefix Proton made, `system32\mscoree.dll` is a symlink
into the Proton build's read-only files, so Wine reports it read-only and `DeleteFileW` is denied
(error 5).
