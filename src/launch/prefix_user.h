#pragma once

#include <filesystem>
#include <string>

namespace fumarole::launch {

// The Windows user's folder in a prefix. Proton's Wine names the user `steamuser`, every other Wine
// the login name; both names lead to one folder, so a game finds its saves whichever Wine runs it.

// Makes the second name a link to the folder that is there. Where each Wine made a folder of its
// own, the login's files move into `steamuser`'s (merge_files.h), what games wrote through its
// links into the player's own folders is copied there, and the emptied folder stays as
// `<login>.before-joined`. `users` is the prefix's `drive_c/users`; nothing happens before a Wine
// has made it.
void join_user_folders(const std::filesystem::path& users, const std::string& login);

// Makes the user's folder, its second name and the folders a plain Wine would otherwise link to the
// player's own (`Documents`, `Desktop`...). What is there already stays.
void make_user_folders(const std::filesystem::path& users, const std::string& login);

// Renames `folder` to `<folder>.before-joined`, or with a number when that is there.
void set_aside(const std::filesystem::path& folder);

// The user's folder, also before anything made it.
std::filesystem::path user_folder(const std::filesystem::path& users, const std::string& login);

} // namespace fumarole::launch
