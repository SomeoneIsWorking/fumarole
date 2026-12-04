# wine-mono cannot be removed from a prefix that older Proton builds set up

Status: fix landed 2026-12-04, Mac retest pending. On the Fedora copy: `remove_wine_mono`
removes the registration of a product whose cached package is gone (`launcher/msi_registration.*`,
as msizap does) and then uninstalls the rest, which takes the shared `NDP\v4` keys; before scripts
run, `own_system_files` replaces the prefix's 1261 links with copies, so the placeholder deletes.
That copy then stops in the .NET 4.0 extractor (`Failed to get logical drives`, 0x800700cb),
which happens on the untouched copy as well; the Mac's prefix is the next check.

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

Found while fixing it: deleting the linked placeholder with POSIX semantics and the read-only
attribute ignored (`FileDispositionInfoEx`) made Wine remove the link's target, GE-Proton11-5's
own `mscoree.dll` (both architectures); they were restored from the checksummed GE-Proton11-5
release and the build's 5721 files compared equal. A link is only ever replaced from the host.

Reported 2026-12-04 by the Mac's coordinator at 2f7de1c, same prefix after the d1e2e7a run:
`fumarole-launch` printed no install-script lines, started `DustAET.exe` at once, and Wine exited
255 with `err:mscoree:CLRRuntimeInfo_GetRuntimeHost Wine Mono is not installed`. The prefix has
no links. The d1e2e7a run had removed the current wine-mono `{C6477445-…}` before failing on the
orphan, so the prefix holds no wine-mono and no Microsoft .NET, while Proton's
`CommonRedist\.NET\4.0` (and 3.5, 4.5.2, 4.6.2, 4.7.2, 4.8) keys say .NET was run. Every .NET game
in that prefix is left without a runtime.

Reproduced on Fedora 2026-12-04: a new GE-Proton11-16 prefix with wine-mono uninstalled and the
DirectX key set skipped every script, as on the Mac. The launcher judged a .NET 4.0 entry by
whether wine-mono's MSI products were installed, so with both runtimes gone Proton's key counted,
and Proton's keys were cleared only when there was a wine-mono product to remove. Now the entry
counts as run only while Microsoft's `mscoree.dll` is in place, readying the prefix always clears
Proton's keys, and the entry fails when the installer leaves no Microsoft `mscoree.dll`.
