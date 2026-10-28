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
// Lower-case hex of a digest, as Steam names chunks and fumarole records hashes.
std::string to_hex(std::string_view digest);

} // namespace fumarole::crypto
