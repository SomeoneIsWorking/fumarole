#pragma once

#include "launch/wine_launch.h"

namespace fumarole::launch {

// Updates `command`'s prefix for its Wine build before the game starts, with mscoree disabled.
// Wine's own update registers mscoree from rundll32; Microsoft's shows a dialog there and the
// update waits on it. Waits for the update's Wine session to end so no process keeps the setting.
void update_prefix_without_mscoree(const WineCommand& command);

} // namespace fumarole::launch
