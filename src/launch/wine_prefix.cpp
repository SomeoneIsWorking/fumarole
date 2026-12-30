#include "launch/wine_prefix.h"

#include "launch/wine_file_marker.h"

#include <lucent/log.h>
#include <lucent/wine_prefix.h>

#include <algorithm>
#include <system_error>
#include <utility>

#include <vector>

namespace fumarole::launch {

namespace fs = std::filesystem;
using namespace lucent::wine_prefix;

void adopt_app_prefixes(const fs::path& prefixes, const fs::path& shared) {
    std::error_code error;
    std::vector<fs::path> apps;
    if (fs::is_directory(prefixes, error)) {
        for (const fs::directory_entry& entry : fs::directory_iterator(prefixes, error)) {
            const std::string name = entry.path().filename().string();
            if (entry.is_directory(error) && !name.empty() && std::ranges::all_of(name, [](char c) {
                    return c >= '0' && c <= '9';
                })) {
                apps.push_back(entry.path());
            }
        }
    }
    if (!apps.empty() && !fs::exists(shared, error)) {
        const auto richest = std::ranges::max_element(apps, {}, registry_keys);
        fs::rename(*richest, shared, error);
        if (error) {
            lucent::warn("prefix", "cannot make {} the shared prefix: {}", richest->string(),
                         error.message());
            return;
        }
        lucent::info("prefix", "{} is now the shared prefix {}", richest->string(),
                     shared.string());
        apps.erase(richest);
    }
    for (const fs::path& app : apps) {
        const std::string origin = app.filename().string();
        merge_files(app / "drive_c" / "users", shared / "drive_c" / "users", origin);
        merge_files(app / "drive_c" / "ProgramData", shared / "drive_c" / "ProgramData", origin);
        carry_game_keys(app, shared);
        fs::remove_all(app, error);
        lucent::info("prefix", "folded app {}'s prefix into {}", origin, shared.string());
    }
    if (fs::is_directory(prefixes, error) && fs::is_empty(prefixes, error)) {
        fs::remove(prefixes, error);
    }
}

WinePrefix::WinePrefix(fs::path root, std::string user_name)
    : home_(root), root_(std::move(root)), user_name_(std::move(user_name)) {
}

WinePrefix WinePrefix::shared(const fs::path& data_dir, std::string user_name) {
    WinePrefix prefix(data_dir / "prefix", std::move(user_name));
    adopt_app_prefixes(data_dir / "prefixes", prefix.root_);
    join_user_folders(prefix.root_ / "drive_c" / "users", prefix.user_name_);
    return prefix;
}

WinePrefix WinePrefix::for_wine(const fs::path& data_dir, std::string user_name,
                                const fs::path& wine) {
    WinePrefix prefix = shared(data_dir, std::move(user_name));
    prefix.root_ = prefix_for(prefix.home_, wine);
    prefix.others_ = other_prefixes(prefix.home_, prefix.root_);
    return prefix;
}

bool WinePrefix::is_settled(const fs::path& data_dir, const std::string& user_name,
                            const fs::path& wine) {
    const fs::path home = data_dir / "prefix";
    const fs::path root = prefix_for(home, wine);
    std::error_code error;
    if (fs::exists(data_dir / "prefixes", error) || !fs::exists(root / "user.reg", error) ||
        lucent::wine_prefix::needs_update(root, wine)) {
        return false;
    }
    const fs::path users = home / "drive_c" / "users";
    return fs::equivalent(users / "steamuser", users / user_name, error) && !error &&
           fs::equivalent(users, root / "drive_c" / "users", error) && !error;
}

bool WinePrefix::lacks_carried_keys() const {
    std::error_code error;
    return !others_.empty() && !fs::exists(root_ / "user.reg", error);
}

void WinePrefix::carry_keys() const {
    if (others_.empty() || is_in_use(root_)) {
        return;
    }
    for (const fs::path& other : others_) {
        carry_game_keys(other, root_);
    }
}

void WinePrefix::own_user_folders() const {
    make_user_folders(home_ / "drive_c" / "users", user_name_);
    if (root_ != home_) {
        share_folders(home_, root_, user_name_);
    }
}

bool WinePrefix::has_microsoft_mscoree() const {
    const std::filesystem::path mscoree =
        root_ / "drive_c" / "windows" / "system32" / "mscoree.dll";
    return std::filesystem::is_regular_file(mscoree) && !is_wine_file(mscoree);
}

bool WinePrefix::needs_update(const std::filesystem::path& wine) const {
    return lucent::wine_prefix::needs_update(root_, wine);
}

void WinePrefix::own_system_files() const {
    std::vector<fs::path> links;
    for (const char* dir : {"system32", "syswow64"}) {
        const fs::path system = root_ / "drive_c" / "windows" / dir;
        std::error_code error;
        if (!fs::is_directory(system, error)) {
            continue;
        }
        for (const fs::directory_entry& entry : fs::recursive_directory_iterator(system)) {
            if (entry.is_symlink()) {
                links.push_back(entry.path());
            }
        }
    }
    size_t copied = 0;
    for (const fs::path& link : links) {
        const fs::path target = link.parent_path() / fs::read_symlink(link);
        std::error_code error;
        if (!fs::is_regular_file(target, error)) {
            continue;
        }
        fs::path copy = link;
        copy += ".fumarole-copy";
        fs::copy_file(target, copy, fs::copy_options::overwrite_existing);
        fs::permissions(copy, fs::perms::owner_read | fs::perms::owner_write |
                                  fs::perms::group_read | fs::perms::others_read);
        fs::rename(copy, link);
        ++copied;
    }
    if (copied > 0) {
        lucent::info("launch", "prefix {}: {} linked system files replaced by copies",
                     root_.string(), copied);
    }
}

cloud::WindowsFolders WinePrefix::folders(const fs::path& install) const {
    const fs::path user = user_folder(root_ / "drive_c" / "users", user_name_);
    const fs::path appdata = user / "AppData";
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
