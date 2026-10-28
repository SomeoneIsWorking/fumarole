#pragma once

#include <cstdint>
#include <filesystem>
#include <string_view>

namespace fumarole::cloud {

// Writes a cloud file atomically, made private, with its cloud timestamp (Unix seconds) as mtime.
void write_cloud_file(const std::filesystem::path& path, std::string_view contents,
                      std::uint64_t timestamp);

// A local file's last write time in Unix seconds, as an upload's timestamp.
std::uint64_t file_timestamp(const std::filesystem::path& path);

} // namespace fumarole::cloud
