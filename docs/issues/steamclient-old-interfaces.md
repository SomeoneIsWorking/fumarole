# SteamClient015 and older are not served

`steamclient.dll` serves `SteamClient017` and newer. Games built on older SDKs stop at
`SteamAPI_Init`: Guacamelee! Super Turbo Championship Edition (275390) asks for `SteamClient014`
(its `steam_api.dll` names `SteamClient015`), logs `unknown interface version SteamClient014` and
exits with 53.

Dust: An Elysian Tail (236090, Windows build, on the Mac 2026-11-28) stops the same way:
`unknown interface version SteamClient012`, then Wine exits 0 with no game window.

Other owned Windows games on older SDKs, by the `SteamClient` string in their `steam_api.dll`:
Borderlands 2 and Gatling Gears (`SteamClient012`), Lara Croft and the Guardian of Light
(`SteamClient009`).

These `steam_api.dll`s predate the flat API, so their slot order has to come from decompiling the
dll's accessors rather than `flat_api.py`'s `SteamAPI_<Interface>_<Method>` exports.
