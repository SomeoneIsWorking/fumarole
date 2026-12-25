#pragma once

#include "kv/key_values.h"

#include <filesystem>
#include <string>
#include <vector>

namespace fumarole::launch {

// The files of the Windows game in `install` that Steam makes for one Windows folder (Valve's
// Custom Executable Generation), relative to the install with `/` between folders: those its app
// info marks (`config/checkguid`, or `config/checkguids` separated by `;`) that hold the name of
// the channel such a program asks Steam over. Later builds of some marked games no longer do, and
// start as they are. A marked name without a folder may be anywhere in the install.
std::vector<std::string> steam_made_files(const kv::Node& app_info,
                                          const std::filesystem::path& install);

} // namespace fumarole::launch
