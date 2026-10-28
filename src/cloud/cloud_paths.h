#pragma once

#include "cloud/save_locations.h"

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fumarole::cloud {

// The Windows folders an app's Auto-Cloud roots name, as this machine has them.
struct WindowsFolders {
    std::filesystem::path documents;
    std::filesystem::path appdata_roaming;
    std::filesystem::path appdata_local;
    std::filesystem::path appdata_local_low;
    std::filesystem::path saved_games;
    std::filesystem::path game_install;
};

struct LocalFile {
    std::filesystem::path path;
    // ERemoteStoragePlatform bits a new upload of the file syncs to.
    std::uint32_t platforms = kPlatformAll;
};

// Where each of an app's cloud files lives on this machine: an ISteamRemoteStorage file (no
// `%Root%` prefix) in the local cloud store, an Auto-Cloud file (`%WinAppDataRoaming%Game/save`)
// under its root folder, where the game reads and writes it.
class CloudPaths {
  public:
    CloudPaths(std::filesystem::path remote_dir, WindowsFolders folders,
               std::vector<SaveLocation> locations);

    // Nothing for a root this machine has no folder for or a path that leaves its folder.
    std::optional<std::filesystem::path> local_path(std::string_view cloud_path) const;
    // Every file here that belongs in the cloud, by cloud path: the whole store and the files the
    // save locations for Windows match.
    std::map<std::string, LocalFile> local_files() const;

  private:
    std::optional<std::filesystem::path> root_dir(std::string_view root) const;

    std::filesystem::path remote_dir_;
    WindowsFolders folders_;
    std::vector<SaveLocation> locations_;
};

} // namespace fumarole::cloud
