#pragma once

#include "cloud/cloud_paths.h"

#include <cstdint>
#include <filesystem>
#include <string>

namespace fumarole::launch {

// An app's Wine prefix, `<data>/prefixes/<appid>`, and the Windows user's folders in it. Wine
// populates the prefix on the app's first start and names its user after the login name.
class WinePrefix {
  public:
    WinePrefix(const std::filesystem::path& data_dir, std::uint32_t app_id, std::string user_name);

    const std::filesystem::path& root() const {
        return root_;
    }
    // The user's folders, also before Wine has made them; `install` is the game's install folder.
    cloud::WindowsFolders folders(const std::filesystem::path& install) const;

  private:
    std::filesystem::path root_;
    std::string user_name_;
};

} // namespace fumarole::launch
