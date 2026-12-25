#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace fumarole::launch {

// A prefix holds system files for one processor, and a Wine for another cannot open it: on a Mac
// the arm64 Wine and the Intel builds that run under Rosetta. Each kind has a prefix of its own,
// and a player's files are in both. Everything here works on files, without starting a Wine.

// `shared` when `wine` can open it, or when nothing says otherwise; else `<shared>-<processor>`.
std::filesystem::path prefix_for(const std::filesystem::path& shared,
                                 const std::filesystem::path& wine);

// The prefixes beside `root` that hold games' settings: `shared` and its `<shared>-<processor>`s.
std::vector<std::filesystem::path> other_prefixes(const std::filesystem::path& shared,
                                                  const std::filesystem::path& root);

// Makes `own`'s users and ProgramData lead to `shared`'s. Files `own` had there first move across
// as merge_files moves them, and the emptied folders stay as `<name>.before-joined`.
void share_folders(const std::filesystem::path& shared, const std::filesystem::path& own,
                   const std::string& login);

// Whether a wineserver runs in the prefix.
bool is_in_use(const std::filesystem::path& prefix);

} // namespace fumarole::launch
