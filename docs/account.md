# Account (`src/account/`)

- Sign-in: `Authentication.BeginAuthSessionViaQR#1` with platform SteamClient and website id
  `Client`; the challenge URL becomes `scratch/auth/qr.png`, or the PNG `auth --qr` names (openSU
  shows it while the player signs in), deleted on approval. `PollAuthSessionStatus` runs at the
  returned interval; a new challenge URL (about every 21 s) rewrites the PNG; an expired session
  starts a new one. The CM closes a connection that has not logged on after about 64 s; the auth
  session lives on Steam's side, so polling continues on a new connection. Approval yields a
  refresh token, then a fresh connection logs on once to record the steam id.
- Sign-in from the desktop client (`steam_login.*`, `fumarole auth --from-steam`): reuses the
  Steam client's own saved login on this machine, strictly read-only; it never starts, changes or
  signs out the desktop client. The account is one of the entries in
  `<Steam root>/config/loginusers.vdf` whose token the `ConnectCache` below holds: the one with
  `MostRecent "1"`, else the only one (only `AccountName` and `MostRecent` are read). Several with
  a token and none marked most recent is refused. Its refresh token is the `ConnectCache` value in
  `<Steam root>/local.vdf` under `MachineUserConfigStore/Software/Valve/Steam/ConnectCache`, keyed
  by lower-case-hex `crc32(lower(account_name))` + `"1"`. The value is a lower-case-hex blob whose
  first 16 bytes are the IV under AES-256-ECB (no padding) and the rest the token under AES-256-CBC
  (PKCS7), the AES key being `SHA256(lower(account_name))` (SteamKit `CryptoHelper.SymmetricDecrypt`;
  see `docs/prior-art.md`). Steam roots tried, in order: `~/.local/share/Steam`, `~/.steam/steam`,
  then the Flatpak `~/.var/app/com.valvesoftware.Steam/.local/share/Steam`. The log line is "found the
  desktop client's saved login" and nothing identifying; the token, the account name and
  the VDF contents are never printed or copied. If no saved login is present or the token cannot be
  decrypted, it fails with a message to sign in by QR.
- Storage: `$XDG_CONFIG_HOME/fumarole/account` (dir 0700, file 0600, written atomically) holds
  account name, steam id and refresh token. The token is never logged, and printed only by
  `auth --export`.
- Copying the sign-in to another machine (`fumarole auth --export`, `--import`; openSU pipes one
  into the other over its sealed LAN link): `--export` prints the stored account, else the desktop
  client's saved login as `--from-steam` reads it, as one JSON line on stdout,
  `{"account_name","steam_id","refresh_token"}` (`account_json`, the steam id a decimal string, 0
  when not yet known). `--import` reads that line on stdin (`account_from_json`), logs on with it
  as `auth` does, which checks the token and fills the steam id, and only then stores it. Both
  exit 1 with the reason on stderr when there is no account or the line is not one; a refused
  logon stores nothing.
- Web login (`web_login.*`, `fumarole web-session`): after logon,
  `Authentication.GenerateAccessTokenForApp#1` with the stored refresh token and steam id gives a
  web access token; Steam's `steamLoginSecure` cookie is `<steam id>%7C%7C<access token>`, which
  signs in to steamcommunity.com (and its OpenID sign-in for other sites). Printed as JSON on
  stdout for the caller; never logged.
- Logon: `ClientLogon` with the refresh token in `access_token`, desktop instance steam id in the
  header. The response's steam id and session id stamp every later header. Each logon sends a
  logon ID of its own (a random obfuscated private IP), since Steam ends a session of the account
  whose logon ID a new logon repeats; so a game's session, `list` and `updates` run side by side.
- The stored sign-in's use (`stored_sign_in.*`), for every logon but that of a new sign-in:
  - A token whose own `exp` claim (`refresh_token.*`) has passed is `SignInEnded`, exit 77, before any
    connection. A token that names no expiry is tried.
  - EResult 5 is Steam refusing for a while after many logons
    (`docs/issues/many-logons-refused.md`): `SignInsRefused`, exit 75. The first refusal's time is kept
    in `refused-since` beside the account, and removed by an accepted logon or a new sign-in. From 24
    hours on (`kRefusedTooLong`) it is `SignInEnded`.
  - Any other refusal is `LogonRefused` with the EResult, exit 1, as every refusal of a new sign-in is.
  - The stored sign-in is never changed or removed by any of these.
- Licences: Steam sends `ClientLicenseList` after logon. Licences flagged pending, expired,
  cancelled or not activated are dropped; the rest are resolved to app ids from the `appids` of
  their PICS package info (binary KeyValues after a 4-byte prefix), using each licence's access
  token. A list without licences, or an answer that leaves out a package or an app asked for, is an
  error (`pics_answer.*`), so a refused or limited request never reads as a smaller library.
- Free licences: `Licences::obtain` asks for an app the account has no licence for with
  `ClientRequestFreeLicense` (EMsg 5572/5573). Steam grants it for a demo or a free-to-play game
  and sends the licence list again; for any other app `granted_appids` is empty.
- Session extras: `ClientAccountInfo` gives the persona name and IP country; the logon response's
  `rtime32_server_time` anchors Steam's clock; game connect tokens are kept up to
  `max_tokens_to_keep`, oldest dropped. The logon language (`kClientLanguage`, "english") also
  picks depots and answers a game's language questions.
- Auth session tickets (`auth_tickets.*`): `u32 len + game connect token`, then a 24-byte session
  header (`24, 1, ticket type 2, public IPv4, private IPv4 0, timestamp ms, sequence`); its CRC32
  identifies it in `CMsgClientAuthList` (all active tickets, re-sent on each change), and
  `ClientAuthListAck` lists acknowledged CRCs. The game gets that part plus `u32 len + app
  ownership ticket`.
  `issue` takes a remote identity string; when set, it plus a NUL goes in the ticket's
  `server_secret` (SteamKit `SteamAuthTicket.cs` does the same with `str:<identity>` for web API
  tickets).
- DLC (`dlc.*`): `extended/listofdlc` of the app's PICS info, each DLC's own info for
  `common/name` and `common/releasestate` (`released` = available), owned per the licences. A
  listed DLC without app info is left out.
- Tickets: `ClientGetAppOwnershipTicket` and `ClientRequestEncryptedAppTicket`, logged by size and
  validity (ownership: steam id, app id, expiry, length; encrypted: CRC) only.
