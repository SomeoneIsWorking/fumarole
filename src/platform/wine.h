#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace fumarole::platform {

// Windows builds only. Under Wine: the Windows path (on Wine's drive mapping) of a path on the
// host's file system. On Windows itself: nullopt.
std::optional<std::filesystem::path> wine_host_path(const std::string& host_path);

} // namespace fumarole::platform
