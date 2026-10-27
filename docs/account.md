# Account (`src/account/`)

- Sign-in: `Authentication.BeginAuthSessionViaQR#1` with platform SteamClient and website id
  `Client`; the challenge URL becomes `scratch/auth/qr.png`. `PollAuthSessionStatus` runs at the
  returned interval; a new challenge URL rewrites the PNG; an expired session starts a new one.
  Approval yields a refresh token.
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
