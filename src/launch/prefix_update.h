#pragma once

#include "launch/wine_launch.h"

#include <filesystem>

namespace fumarole::launch {

// Whether the prefix was left half made, so Wine has to set it up again: an update_prefix that was
// stopped or failed, or a prefix without its registry or system files. Wine itself does not tell:
// it notes the update as done before it begins. What a stopped Proton script left is for the script
// to complete, when `command` runs through one.
bool is_half_made(const WineCommand& command);

// Sets `command`'s prefix up for its Wine build before the game starts, and waits for that Wine
// session to end: Wine starts its drivers before the setup has written them, so the session that
// does it has no controllers. A half-made prefix is completed; nothing of the player's in it is
// touched. Throws when the prefix is not whole at the end, and the next start tries again.
// With `microsoft_mscoree` in the prefix, mscoree is off meanwhile: Wine's setup registers it from
// rundll32, where Microsoft's shows a dialog and waits. It is off too when Wine would ask for a
// Mono nobody can give it (finds_mono; `cache` is Wine's folder of downloads).
void update_prefix(const WineCommand& command, bool microsoft_mscoree,
                   const std::filesystem::path& cache);

} // namespace fumarole::launch
