#pragma once

#include "launch/wine_launch.h"

// The shared prefix's Wine session as one unit, for the program that groups the games running in
// it (openSU): it starts the session before the first game, so wineserver, services.exe and
// explorer.exe belong to the caller's prefix-wide process group rather than to one game's, and ends
// it after the last.
namespace fumarole::launch {

// Runs `command` (WineLauncher::prefix_session) and returns once its holder reports the session up;
// the holder and Wine's shared processes keep running. Throws with the reason when it fails.
void start_prefix_session(const WineCommand& command);

// Ends the prefix's whole Wine session (`wineserver -k`) and returns once the server is gone.
void stop_prefix_session(const WineCommand& command);

} // namespace fumarole::launch
