#pragma once

#include <filesystem>

namespace fumarole::launch {

// Whether `path` is one of Wine's own PE files (a builtin or a placeholder such as Wine's
// mscoree.dll), as opposed to a Windows vendor's.
bool is_wine_file(const std::filesystem::path& path);

} // namespace fumarole::launch
