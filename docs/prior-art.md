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
| [SteamRE/SteamKit](https://github.com/SteamRE/SteamKit) (SteamKit2), content | LGPL-2.1 | read via `gh api`, `24131c045655ddaa1e0e60880b2b1af28f69e89c` (2026-10-28) | Reference reading only, never cloned, built or copied: the manifest section magics and filename decryption (`Types/DepotManifest.cs`), chunk processing (`Steam/CDN/DepotChunk.cs`: ECB IV + CBC, VZip/VZstd/PKZip, Adler-32 seed 0), the VZip and VZstd frame layouts (`Util/VZipUtil.cs`, `Util/VZstdUtil.cs`), manifest and chunk URLs (`Steam/CDN/Client.cs`), the ContentServerDirectory calls (`Steam/Handlers/SteamContent/SteamContent.cs`) and the server-list fields (`Steam/WebAPI/ContentServerDirectoryService.cs`). |
| [SteamRE/DepotDownloader](https://github.com/SteamRE/DepotDownloader) | GPL-2.0 | read via `gh api`, `49717a7aeb68f3762744b44dbb6d8a01a9ac88da` (2026-10-28) | Reference reading only: depot selection by `oslist`/`osarch`/`language`/`lowviolence`, depot access through package `depotids`, `depotfromapp`, the five-minute manifest request code, CDN server filtering (`SteamCache`/`CDN`, `allowed_app_ids`, weighted load) and CDN auth tokens only after a 403 (`ContentDownloader.cs`, `CDNClientPool.cs`, `Steam3Session.cs`). fumarole's downloader is its own design. |
| SteamDatabase/Protobufs, content | Unlicense | same pin | `steammessages_clientserver_2.proto` (depot key), `steammessages_contentsystem.steamclient.proto` (ContentServerDirectory), `content_manifest.proto` (manifest sections). |
| [tukaani-project/xz](https://github.com/tukaani-project/xz) (liblzma) | 0BSD | release v5.8.4, tarball sha256 `0014c788…91d9` (GitHub asset digest) | Raw LZMA1 decoding of VZip chunks, built into the shared prefix. |
| [facebook/zstd](https://github.com/facebook/zstd) | BSD-3-Clause (dual GPL-2.0) | release v1.5.7, tarball sha256 `eb33e51f…6fa3` (release `.sha256`) | zstd decoding of VZstd chunks, built into the shared prefix. |

Build match: there is no "target build" in the RE sense; the CM protocol is live and versioned by
`protocol_version` 65580. The steam_api ABI is observed per game from its shipped
`libsteam_api.so` (interface version strings such as `SteamClient020`, `SteamUser023`).
