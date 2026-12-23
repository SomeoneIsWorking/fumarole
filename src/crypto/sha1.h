#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

namespace fumarole::crypto {

inline constexpr std::size_t kSha1Size = 20;

// Raw 20-byte SHA-1 digests; throw if the file cannot be read.
std::string sha1(std::string_view bytes);
std::string sha1_file(const std::filesystem::path& path);

} // namespace fumarole::crypto
