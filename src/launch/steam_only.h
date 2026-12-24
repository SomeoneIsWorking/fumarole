#pragma once

#include "kv/key_values.h"

#include <filesystem>

namespace fumarole::launch {

// Whether the Windows game in `install` asks the Steam client itself whether this account may run
// it (Valve's Custom Executable Generation), so that it only starts through Steam: a file its app
// info marks (`config/checkguid`) holds the name of the channel it asks over. Later builds of some
// marked games no longer do, and those start here.
bool needs_steam_itself(const kv::Node& app_info, const std::filesystem::path& install);

} // namespace fumarole::launch
