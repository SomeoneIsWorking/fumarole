#pragma once

#include <filesystem>
#include <string>

namespace fumarole::fs {

// The whole of `path`'s bytes. Throws when it cannot be opened.
std::string read_file(const std::filesystem::path& path);

} // namespace fumarole::fs
