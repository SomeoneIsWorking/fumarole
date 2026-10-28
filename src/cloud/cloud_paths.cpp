#include "cloud/cloud_paths.h"

#include "fs/relative_path.h"

#include <lucent/text.h>

#include <stdexcept>
#include <utility>

namespace fumarole::cloud {

namespace {

// Steam writes this marker into Auto-Cloud folders; it is never a save.
constexpr std::string_view kAutoCloudMarker = "steam_autocloud.vdf";

bool same_letter(const char& a, const char& b) {
    return lucent::text::ascii_iequals(std::string_view(&a, 1), std::string_view(&b, 1));
}

// `*` and `?` wildcards, case-insensitive as Windows matches names.
bool matches(std::string_view pattern, std::string_view name) {
    size_t p = 0;
    size_t n = 0;
    size_t star = std::string_view::npos;
    size_t resume = 0;
    while (n < name.size()) {
        if (p < pattern.size() && (pattern[p] == '?' || same_letter(pattern[p], name[n]))) {
            ++p;
            ++n;
        } else if (p < pattern.size() && pattern[p] == '*') {
            star = p++;
            resume = n;
        } else if (star != std::string_view::npos) {
            p = star + 1;
            n = ++resume;
        } else {
            return false;
        }
    }
    while (p < pattern.size() && pattern[p] == '*') {
        ++p;
    }
    return p == pattern.size();
}

std::optional<std::filesystem::path> under(const std::filesystem::path& dir,
                                           std::string_view relative) {
    try {
        return relative.empty() ? dir : dir / fs::relative_path(relative);
    } catch (const std::runtime_error&) {
        return std::nullopt;
    }
}

} // namespace

CloudPaths::CloudPaths(std::filesystem::path remote_dir, WindowsFolders folders,
                       std::vector<SaveLocation> locations)
    : remote_dir_(std::move(remote_dir)), folders_(std::move(folders)),
      locations_(std::move(locations)) {
}

std::optional<std::filesystem::path> CloudPaths::root_dir(std::string_view root) const {
    const std::pair<std::string_view, const std::filesystem::path*> roots[] = {
        {"WinMyDocuments", &folders_.documents},
        {"WinAppDataRoaming", &folders_.appdata_roaming},
        {"WinAppDataLocal", &folders_.appdata_local},
        {"WinAppDataLocalLow", &folders_.appdata_local_low},
        {"WinSavedGames", &folders_.saved_games},
        {"GameInstall", &folders_.game_install},
    };
    for (const auto& [name, dir] : roots) {
        if (lucent::text::ascii_iequals(name, root) && !dir->empty()) {
            return *dir;
        }
    }
    return std::nullopt;
}

std::optional<std::filesystem::path> CloudPaths::local_path(std::string_view cloud_path) const {
    if (!cloud_path.starts_with('%')) {
        return under(remote_dir_, cloud_path);
    }
    size_t end = cloud_path.find('%', 1);
    if (end == std::string_view::npos) {
        return std::nullopt;
    }
    std::optional<std::filesystem::path> root = root_dir(cloud_path.substr(1, end - 1));
    if (!root) {
        return std::nullopt;
    }
    return under(*root, cloud_path.substr(end + 1));
}

std::map<std::string, LocalFile> CloudPaths::local_files() const {
    std::map<std::string, LocalFile> files;
    std::error_code error;
    if (std::filesystem::is_directory(remote_dir_, error)) {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(remote_dir_)) {
            if (entry.is_regular_file()) {
                files[entry.path().lexically_relative(remote_dir_).generic_string()] =
                    LocalFile{entry.path(), kPlatformAll};
            }
        }
    }
    for (const SaveLocation& location : locations_) {
        if ((location.platforms & kPlatformWindows) == 0) {
            continue;
        }
        std::optional<std::filesystem::path> root = root_dir(location.root);
        std::optional<std::filesystem::path> dir =
            root ? under(*root, location.path) : std::nullopt;
        if (!dir || !std::filesystem::is_directory(*dir, error)) {
            continue;
        }
        auto add = [&](const std::filesystem::directory_entry& entry) {
            std::string name = entry.path().filename().string();
            if (!entry.is_regular_file() || name == kAutoCloudMarker ||
                !matches(location.pattern, name)) {
                return;
            }
            files[location.cloud_prefix() +
                  entry.path().lexically_relative(*dir).generic_string()] =
                LocalFile{entry.path(), location.platforms};
        };
        if (location.recursive) {
            for (const auto& entry : std::filesystem::recursive_directory_iterator(*dir)) {
                add(entry);
            }
        } else {
            for (const auto& entry : std::filesystem::directory_iterator(*dir)) {
                add(entry);
            }
        }
    }
    return files;
}

} // namespace fumarole::cloud
