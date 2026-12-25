#include "launch/steam_only.h"

#include "fs/read_file.h"
#include "launch/wine_launch.h"

#include <lucent/text.h>
#include <lucent/wine_prefix.h>

#include <algorithm>
#include <optional>
#include <string_view>

namespace fumarole::launch {

namespace {

constexpr std::string_view kSteamChannel = "STEAM_DRM_IPC";

std::vector<std::string> marked_names(const kv::Node& app_info) {
    std::vector<std::string> names;
    for (const char* key : {"config/checkguid", "config/checkguids"}) {
        std::string_view list = app_info.text(key);
        while (!list.empty()) {
            const std::size_t end = std::min(list.find(';'), list.size());
            if (end > 0) {
                names.emplace_back(list.substr(0, end));
            }
            list.remove_prefix(std::min(end + 1, list.size()));
        }
    }
    return names;
}

// The marked file in `install`: at its path, else the one of that name in a folder.
std::optional<std::filesystem::path> find_marked(const std::filesystem::path& install,
                                                 const std::string& name) {
    std::filesystem::path file = lucent::wine_prefix::path_under(install, name);
    if (std::filesystem::is_regular_file(file)) {
        return file;
    }
    std::error_code error;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(install, error)) {
        if (lucent::text::ascii_iequals(entry.path().filename().string(), name) &&
            entry.is_regular_file()) {
            return entry.path();
        }
    }
    return std::nullopt;
}

} // namespace

std::vector<std::string> steam_made_files(const kv::Node& app_info,
                                          const std::filesystem::path& install) {
    std::vector<std::string> files;
    for (const std::string& name : marked_names(app_info)) {
        const std::optional<std::filesystem::path> file = find_marked(install, name);
        if (!file || fs::read_file(*file).find(kSteamChannel) == std::string::npos) {
            continue;
        }
        std::string relative = file->lexically_relative(install).generic_string();
        if (std::ranges::find(files, relative) == files.end()) {
            files.push_back(std::move(relative));
        }
    }
    return files;
}

} // namespace fumarole::launch
