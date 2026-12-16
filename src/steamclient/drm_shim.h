#pragma once

// SteamStub games load Valve's own signed steamclient (the launcher points ActiveProcess at it so
// the DRM's signature check passes). fumarole's steamclient is injected into the game and, from
// here, loads that genuine steamclient and redirects its CreateInterface to fumarole's, so every
// interface the DRM and the game ask for is fumarole's. A no-op unless the launcher set
// FUMAROLE_GENUINE_STEAMCLIENT_DIR (launch/launcher_contract.h). Windows only.
// See docs/plans/steamstub-signed-shell.md.
namespace fumarole::steamclient {

void install_drm_shim();

} // namespace fumarole::steamclient
