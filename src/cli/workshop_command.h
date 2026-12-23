#pragma once

#include "config/config.h"

#include <optional>
#include <string>
#include <vector>

namespace fumarole::cli {

// `workshop`: an app's Workshop items listed, searched, subscribed to and downloaded, one command
// or, as `session`, commands from stdin over one sign-in; JSON lines on stdout
// (docs/workshop.md). Nothing when the arguments are not a command.
std::optional<int> workshop(const Config& config, const std::vector<std::string>& arguments);

} // namespace fumarole::cli
