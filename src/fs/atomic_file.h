#pragma once

#include <filesystem>
#include <string_view>
#include <sys/types.h>

namespace fumarole::fs {

// Replaces `path` with `bytes` through a synced temporary file and a rename, so readers see the
// old or the new content, never a part. The file gets `mode`. Throws on failure.
void write_file_atomically(const std::filesystem::path& path, std::string_view bytes, mode_t mode);

} // namespace fumarole::fs
