# Ideas

## XNA games on FNA as 64-bit processes (2026-12-05)

XNA games are 32-bit only (`32BITREQUIRED`, x86 natives); on FNA they could run 64-bit and lose
the 32-bit .NET JIT's x87 hitches. That needs the flag cleared when FNA's loader relinks the game in memory,
x64 FNA natives from the runner, and a 64-bit counterpart for every native DLL the game itself
P/Invokes. Games whose only natives are FNA's could go 64-bit as they are. For a game-owned 32-bit
DLL (Dust's `SteamWrapper.dll`), a general route would be a 64-bit proxy generated from the game's
own `DllImport` signatures, forwarding each call to a 32-bit helper process that loads the original
DLL; nothing title-specific.
