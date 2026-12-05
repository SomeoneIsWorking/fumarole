#pragma once

#include <string>

namespace fumarole::launcher {

// Whether the PE file at `path` is a .NET program: its optional header has a CLR runtime header
// (data directory 14). False for a native program or an unreadable file.
bool is_dotnet_program(const std::wstring& path);

} // namespace fumarole::launcher
