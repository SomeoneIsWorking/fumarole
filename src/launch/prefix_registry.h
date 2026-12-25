#pragma once

#include <cstddef>
#include <filesystem>

namespace fumarole::launch {

// The games' keys under HKCU `Software` (settings, and for some games the progress), as Wine keeps
// them in a prefix's `user.reg`. Read and written as text, without starting Wine.

// Adds to `to` the keys only `from` has and those it has newer. A key it replaces is kept at the
// end of `to`'s `user.reg.older`. Nothing when either has no `user.reg`.
void carry_game_keys(const std::filesystem::path& from, const std::filesystem::path& to);

// How many keys the prefix's `user.reg` has.
std::size_t registry_keys(const std::filesystem::path& prefix);

} // namespace fumarole::launch
