#pragma once

// SteamStub games load Valve's own signed steamclient, which their DRM's signature check needs: the
// launcher writes a view of ActiveProcess naming it for this game only, and the game's HKCU points
// at that view from injection until the DRM's first CreateInterface. fumarole's steamclient is
// injected into the game and, from here, loads that genuine steamclient and redirects its
// CreateInterface to fumarole's, so every interface the DRM and the game ask for is fumarole's. A
// no-op unless the launcher set FUMAROLE_GENUINE_STEAMCLIENT_DIR (launch/launcher_contract.h).
// Windows only. See docs/plans/steamstub-signed-shell.md.
namespace fumarole::steamclient {

void install_drm_shim();
// The game's HKCU back to the prefix's own; called on every CreateInterface, acts on the first.
void leave_steamstub_view();

} // namespace fumarole::steamclient
