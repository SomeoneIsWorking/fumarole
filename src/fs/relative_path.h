#pragma once

#include <filesystem>
#include <string_view>

namespace fumarole::fs {

// A name Steam gives for a file under some directory (a depot manifest entry, a cloud file), with
// `\` or `/` separators, as a relative path; throws if it is empty, absolute or has `..`.
std::filesystem::path relative_path(std::string_view name);

} // namespace fumarole::fs
