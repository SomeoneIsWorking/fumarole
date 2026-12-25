#pragma once

#include <filesystem>
#include <string_view>

namespace fumarole::launch {

// Moves every regular file under `from` to the same place under `to`, names matched as Windows
// matches them. Of two different files the newer stays and the older is kept beside it as
// `<name>.older-<origin>`; of two equal ones `from`'s stays where it is. Links are left.
void merge_files(const std::filesystem::path& from, const std::filesystem::path& to,
                 std::string_view origin);

// Copies from `outside` what games wrote there instead of to `inside`: for each folder under
// `inside` that holds files, the files of the same folder under `outside` that `inside` lacks or
// has older. An older one is kept as `merge_files` keeps it, and `outside` does not change.
void copy_newer_files(const std::filesystem::path& outside, const std::filesystem::path& inside,
                      std::string_view origin);

} // namespace fumarole::launch
