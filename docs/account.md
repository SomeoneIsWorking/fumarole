# Account (`src/account/`)

- Sign-in: `Authentication.BeginAuthSessionViaQR#1` with platform SteamClient and website id
  `Client`; the challenge URL becomes `scratch/auth/qr.png`. `PollAuthSessionStatus` runs at the
  returned interval; a new challenge URL (about every 21 s) rewrites the PNG; an expired session
  starts a new one. The CM closes a connection that has not logged on after about 64 s; the auth
  session lives on Steam's side, so polling continues on a new connection. Approval yields a
  refresh token, then a fresh connection logs on once to record the steam id.
- Sign-in from the desktop client (`steam_login.*`, `fumarole auth --from-steam`): reuses the
  Steam client's own saved login on this machine, strictly read-only; it never starts, changes or
  signs out the desktop client. The account name is the most-recent entry in
  `<Steam root>/config/loginusers.vdf` (the one with `MostRecent "1"`, else the sole account; only
  `AccountName` and `MostRecent` are read). Its refresh token is the `ConnectCache` value in
  `<Steam root>/local.vdf` under `MachineUserConfigStore/Software/Valve/Steam/ConnectCache`, keyed
  by lower-case-hex `crc32(lower(account_name))` + `"1"`. The value is a lower-case-hex blob whose
  first 16 bytes are the IV under AES-256-ECB (no padding) and the rest the token under AES-256-CBC
  (PKCS7), the AES key being `SHA256(lower(account_name))` (SteamKit `CryptoHelper.SymmetricDecrypt`;
  see `docs/prior-art.md`). Steam roots tried, in order: `~/.local/share/Steam`, `~/.steam/steam`,
  then the Flatpak `~/.var/app/com.valvesoftware.Steam/.local/share/Steam`. The log line is "found
  saved login for the most recent account" and nothing identifying; the token, the account name and
  the VDF contents are never printed or copied. If no saved login is present or the token cannot be
  decrypted, it fails with a message to sign in by QR.
- Storage: `$XDG_CONFIG_HOME/fumarole/account` (dir 0700, file 0600, written atomically) holds
  account name, steam id and refresh token. The token is never logged or printed.
- Logon: `ClientLogon` with the refresh token in `access_token`, desktop instance steam id in the
  header. The response's steam id and session id stamp every later header.
- Licences: Steam sends `ClientLicenseList` after logon. Licences flagged pending, expired,
  cancelled or not activated are dropped; the rest are resolved to app ids from the `appids` of
  their PICS package info (binary KeyValues after a 4-byte prefix), using each licence's access
  token.
- Tickets: `ClientGetAppOwnershipTicket` and `ClientRequestEncryptedAppTicket`, logged by size and
  validity (ownership: steam id, app id, expiry, length; encrypted: CRC) only.
