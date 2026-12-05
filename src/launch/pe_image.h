#pragma once

#include <filesystem>

namespace fumarole::launch {

// Whether the PE file at `path` is a .NET program: its optional header has a CLR runtime header
// (data directory 14). False for a native program or an unreadable file.
bool is_dotnet_program(const std::filesystem::path& path);

} // namespace fumarole::launch
