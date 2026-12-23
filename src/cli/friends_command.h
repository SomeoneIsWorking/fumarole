#pragma once

#include "config/config.h"

#include <optional>
#include <string>
#include <vector>

namespace fumarole::cli {

// `friends session`: the account's friends as they stand and change, and conversations with them,
// for commands from stdin over one sign-in; JSON lines on stdout (docs/friends.md). Nothing when
// the arguments are not a command.
std::optional<int> friends(const Config& config, const std::vector<std::string>& arguments);

} // namespace fumarole::cli
