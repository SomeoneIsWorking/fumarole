#pragma once

#include "launch/wine_launch.h"

namespace fumarole::launch {

// Sets `command`'s prefix up for its Wine build before the game starts, and waits for that Wine
// session to end: Wine starts its drivers before the setup has written them, so the session that
// does it has no controllers. With `microsoft_mscoree` in the prefix, mscoree is off meanwhile:
// Wine's setup registers it from rundll32, where Microsoft's shows a dialog and waits.
void update_prefix(const WineCommand& command, bool microsoft_mscoree);

} // namespace fumarole::launch
