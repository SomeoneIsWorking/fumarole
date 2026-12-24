#include "launch/steam_only.h"

#include "fs/read_file.h"
#include "launch/wine_launch.h"

#include <string>
#include <string_view>

namespace fumarole::launch {

namespace {

constexpr std::string_view kSteamChannel = "STEAM_DRM_IPC";

} // namespace

bool needs_steam_itself(const kv::Node& app_info, const std::filesystem::path& install) {
    const std::string_view marked = app_info.text("config/checkguid");
    if (marked.empty()) {
        return false;
    }
    const std::filesystem::path file = resolve_install_path(install, marked);
    return std::filesystem::is_regular_file(file) &&
           fs::read_file(file).find(kSteamChannel) != std::string::npos;
}

} // namespace fumarole::launch
