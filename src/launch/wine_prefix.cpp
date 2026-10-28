#include "launch/wine_prefix.h"

#include <utility>

namespace fumarole::launch {

WinePrefix::WinePrefix(const std::filesystem::path& data_dir, std::uint32_t app_id,
                       std::string user_name)
    : root_(data_dir / "prefixes" / std::to_string(app_id)), user_name_(std::move(user_name)) {
}

cloud::WindowsFolders WinePrefix::folders(const std::filesystem::path& install) const {
    std::filesystem::path user = root_ / "drive_c" / "users" / user_name_;
    std::filesystem::path appdata = user / "AppData";
    return cloud::WindowsFolders{
        .documents = user / "Documents",
        .appdata_roaming = appdata / "Roaming",
        .appdata_local = appdata / "Local",
        .appdata_local_low = appdata / "LocalLow",
        .saved_games = user / "Saved Games",
        .game_install = install,
    };
}

} // namespace fumarole::launch
