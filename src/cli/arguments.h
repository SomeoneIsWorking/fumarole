#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

// Argument words shared by the CLI's commands.
namespace fumarole::cli {

// A positive decimal app id, else nullopt.
std::optional<std::uint32_t> parse_app_id(std::string_view text);
// Whether `os` names a build's system: windows, macos or linux.
bool is_os(std::string_view os);

} // namespace fumarole::cli
