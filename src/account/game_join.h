#pragma once

#include "account/personas.h"

#include <cstdint>
#include <optional>
#include <string>

namespace fumarole::account {

// The app of the game a user plays; 0 for none, a mod or a game that is not Steam's.
std::uint32_t played_app(const Persona& persona);

// The command line with which the game a user plays joins them: its rich presence's `connect`, or
// the lobby they are in. Nothing when Steam gives no way in, or one that is not plain text.
std::optional<std::string> join_line(const Persona& persona);

} // namespace fumarole::account
