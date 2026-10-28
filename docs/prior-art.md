# Prior art

What exists for the Steam client protocol and the Steamworks in-process interfaces, its licence,
and what fumarole takes from it.

| Source | Licence | Revision | What we take |
|---|---|---|---|
| [SteamDatabase/Protobufs](https://github.com/SteamDatabase/Protobufs) | Unlicense | `6c35e1ad6b5401e4f95cd0923e8145a23613516c` (2026-10-23) | The `.proto` message definitions, fetched at configure time by `cmake/SteamProtobufs.cmake`, each file pinned by SHA-256, compiled with protoc. Never hand-copied. |
| [SteamRE/SteamKit](https://github.com/SteamRE/SteamKit) (SteamKit2) | LGPL-2.1 | read via `gh api`, master as of 2026-10-27 | Reference reading only, never cloned, built or copied: EMsg values (`Resources/SteamLanguage/emsg.steamd`), the shape of `ClientLogon` and the QR auth request, and `CryptoHelper.SymmetricDecrypt` (`SteamKit2/SteamKit2/Util/CryptoHelper.cs`): 16-byte ECB-wrapped IV + AES-256-CBC/PKCS7, as the `local.vdf` ConnectCache token uses. |
| [playtron-os/steam-bus](https://github.com/playtron-os/steam-bus) | GPL-3.0 | read via `gh api`, 2026-10-28 | Reference reading only: the Linux `local.vdf` ConnectCache scheme (`Steam.Config/LocalConfig.cs`, `Config.cs`) — key = lower-hex `crc32(lower(name))`+`"1"`, value = SteamKit-symmetric-encrypted refresh token with key `SHA256(lower(name))`. Confirmed against the user's own saved login. |
| [protocolbuffers/protobuf](https://github.com/protocolbuffers/protobuf) | BSD-3-Clause | release v36.2, tarball sha256 `3d9642a6…6b64` | protoc and the C++ runtime, built from the release tarball into the shared prefix (`tools/fumarole_tools/deps.py`). |
| [abseil/abseil-cpp](https://github.com/abseil/abseil-cpp) | Apache-2.0 | release 20260107.1, tarball sha256 `4314e2a7…0195` | protobuf's runtime dependency, same prefix. |
| Steamworks SDK headers (Valve) | Steamworks SDK licence: no redistribution | — | Not vendored and not copied. In-process interface declarations are written from Valve's public partner documentation (partner.steamgames.com/doc/api) and from observing the ABI a game's own `libsteam_api.so` uses. |
| Goldberg Steam Emulator and its forks | LGPL-3.0 | — | Nothing. Not read. It answers "owned" without asking Steam, which is what fumarole must not do. |
| DepotDownloader | GPL-2.0 | — | Nothing yet; shows SteamKit2 downloading depots, relevant for `install` later. |

Build match: there is no "target build" in the RE sense; the CM protocol is live and versioned by
`protocol_version` 65580. The steam_api ABI is observed per game from its shipped
`libsteam_api.so` (interface version strings such as `SteamClient020`, `SteamUser023`).
