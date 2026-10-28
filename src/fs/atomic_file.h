#pragma once

#include <filesystem>
#include <string_view>

namespace fumarole::fs {

// Readable by everyone (0644) and by the owner only (0600).
inline constexpr std::filesystem::perms kSharedFile =
    std::filesystem::perms::owner_read | std::filesystem::perms::owner_write |
    std::filesystem::perms::group_read | std::filesystem::perms::others_read;
inline constexpr std::filesystem::perms kPrivateFile =
    std::filesystem::perms::owner_read | std::filesystem::perms::owner_write;

// Replaces `path` with `bytes` through a synced temporary file and a rename, so readers see the
// old or the new content, never a part. On POSIX the file gets `mode`; Windows has no mode bits.
// Throws on failure.
void write_file_atomically(const std::filesystem::path& path, std::string_view bytes,
                           std::filesystem::perms mode);

} // namespace fumarole::fs
