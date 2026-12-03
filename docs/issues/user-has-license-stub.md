# UserHasLicenseForApp and BeginAuthSession answer yes without Steam

Status: open.

Found 2026-12-04 with Dust (236090): `SteamWrapper.dll`'s `UserHasLicenseForApp_WRAPPER` calls
`GetAuthSessionTicket`, `BeginAuthSession` with that ticket and the user's own `CSteamID`, then
`UserHasLicenseForApp(own id, 236090)`. The last two are unserved slots, whose stubs return 0:
`k_EBeginAuthSessionResultOK` and `k_EUserHasLicenseResultHasLicense`, an ownership answer nobody
asked Steam for.

Proper fix: validate the ticket through Steam (`ClientAuthList`, `ValidateAuthTicketResponse_t`)
and answer `UserHasLicenseForApp` from that session's licences, `k_EUserHasLicenseResultNoAuth`
for an id without one.
