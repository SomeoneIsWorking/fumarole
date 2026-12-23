#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <vector>

namespace fumarole::fs {

// One thing in a folder; `size` and `modified` are a file's alone.
struct FolderEntry {
    // Relative to the folder.
    std::filesystem::path path;
    std::filesystem::file_type type = std::filesystem::file_type::none;
    std::uint64_t size = 0;
    std::filesystem::file_time_type modified;

    bool operator==(const FolderEntry&) const = default;
};

// Everything in `folder`, by path, so a directory comes before what is in it. Links are not
// followed.
std::vector<FolderEntry> list_folder(const std::filesystem::path& folder);

// Bytes read or written since the last call.
using BytesPassed = std::function<void(std::uint64_t)>;

// Whether `to` holds `entry` of `from` with the same contents.
bool same_entry(const std::filesystem::path& from, const std::filesystem::path& to,
                const FolderEntry& entry, const BytesPassed& passed);

// Puts `entry` of `from` into `to`, replacing what has its name: a file is written beside its
// place, synced, read back from the disk and compared before it takes the name.
void copy_entry(const std::filesystem::path& from, const std::filesystem::path& to,
                const FolderEntry& entry, const BytesPassed& passed);

// Whether a folder can go from beside `a` to beside `b` by a rename.
bool same_drive(const std::filesystem::path& a, const std::filesystem::path& b);

// Removes from `folder` what `copy` has too, then the directories left empty and `folder` itself.
// False when something only `folder` had stays.
bool remove_copied(const std::filesystem::path& folder, const std::filesystem::path& copy);

} // namespace fumarole::fs
