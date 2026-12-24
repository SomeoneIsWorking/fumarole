#pragma once

#include <string>

namespace fumarole::launcher {

// Readies the prefix for a game on PopCap's Steam wrapper (launch/popcap_wrapper.h), so that it
// offers high resolution and keeps the choice; does nothing for any other game. Run before the
// game starts, which reads these at once. What cannot be set is reported and the game starts
// without it.
void ready_popcap_prefix(const std::wstring& game);

} // namespace fumarole::launcher
