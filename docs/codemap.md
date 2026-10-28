# Code map

| Module | Owns |
|---|---|
| `src/config/` | `Config`: the one reader of the environment (config dir, scratch dir, launched app id). |
| `src/kv/` | Valve KeyValues tree; text (VDF) and binary parsers. |
| `src/cm/web_socket.*` | WebSocket transport over libcurl, whole binary messages. |
| `src/cm/directory.*` | CM server list from `ISteamDirectory/GetCMListForConnect`. |
| `src/cm/client.*` | CM connection: protobuf framing, `CMsgMulti`, jobs, service calls, heartbeat. See `docs/cm.md`. |
| `src/cm/emsg.h` | EMsg ids and protocol constants. |
| `src/account/token_store.*` | Stored account name, steam id and refresh token (0600 file). |
| `src/account/qr_image.*` | QR code PNG writer. |
| `src/account/qr_sign_in.*` | IAuthentication QR sign-in flow. See `docs/account.md`. |
| `src/account/steam_login.*` | Reuses the desktop Steam client's saved login (loginusers.vdf most-recent account, local.vdf ConnectCache token). See `docs/account.md`. |
| `src/account/session.*` | Refresh-token logon, licence list and game connect tokens. |
| `src/account/licences.*` | Licences to owned app ids (PICS package info); app names (PICS app info). |
| `src/account/tickets.*` | App ownership and encrypted app ticket requests and their validity checks. |
| `src/cli/main.cpp` | `fumarole` CLI entry point: `auth`, `list`, `ticket`. |
| `cmake/SteamProtobufs.cmake` | Pinned download of SteamDatabase/Protobufs and protoc generation. |
| `tools/fumarole_tools/deps.py` | Pinned third-party builds into the shared prefix. |
| `bootstrap.py`, `run.sh` | Fresh-clone setup: provision, configure, build. |
