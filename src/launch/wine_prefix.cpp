#include "launch/wine_prefix.h"

#include "launch/wine_file_marker.h"

#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <set>
#include <string_view>
#include <system_error>
#include <utility>

#include <sys/stat.h>
#include <vector>

namespace fumarole::launch {

namespace fs = std::filesystem;

namespace {

constexpr std::string_view kProtonUser = "steamuser";
// HKCU keys that are Wine's or Windows' own, not a game's.
constexpr std::array<std::string_view, 5> kSystemKeys = {
    "Software\\\\Wine", "Software\\\\Microsoft", "Software\\\\Classes", "Software\\\\Policies",
    "Software\\\\Valve"};

std::string read_text(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

bool same_bytes(const fs::path& a, const fs::path& b) {
    std::error_code error;
    return fs::file_size(a, error) == fs::file_size(b, error) && read_text(a) == read_text(b);
}

// Moves every regular file under `from` to the same place under `to`; see adopt_app_prefixes.
void merge_files(const fs::path& from, const fs::path& to, std::string_view origin) {
    std::error_code error;
    if (!fs::is_directory(from, error) || fs::is_symlink(from, error)) {
        return;
    }
    std::vector<fs::path> files;
    for (auto it = fs::recursive_directory_iterator(from, error);
         !error && it != fs::recursive_directory_iterator(); it.increment(error)) {
        if (it->is_symlink(error)) {
            it.disable_recursion_pending();
        } else if (it->is_regular_file(error)) {
            files.push_back(it->path());
        }
    }
    std::size_t moved = 0;
    std::size_t kept_older = 0;
    for (const fs::path& file : files) {
        const fs::path target = to / fs::relative(file, from);
        fs::create_directories(target.parent_path(), error);
        if (!fs::exists(target, error)) {
            fs::rename(file, target, error);
            ++moved;
            continue;
        }
        if (same_bytes(file, target)) {
            continue;
        }
        fs::path older = target;
        older += ".older-" + std::string(origin);
        if (fs::last_write_time(file, error) > fs::last_write_time(target, error)) {
            fs::rename(target, older, error);
            fs::rename(file, target, error);
        } else {
            fs::rename(file, older, error);
        }
        lucent::warn("prefix", "{} differs between prefixes; the newer stays, the older is {}",
                     target.string(), older.filename().string());
        ++kept_older;
    }
    if (moved + kept_older > 0) {
        lucent::info("prefix", "{}: {} files moved to {}, {} older copies kept", from.string(),
                     moved, to.string(), kept_older);
    }
}

// `user.reg` as its header and its sections, each keyed by the text between `[` and `]`.
struct Registry {
    std::string header;
    std::vector<std::pair<std::string, std::string>> sections;
};

Registry parse_registry(const std::string& text) {
    Registry registry;
    std::size_t at = 0;
    std::string* current = &registry.header;
    while (at < text.size()) {
        std::size_t end = text.find('\n', at);
        end = end == std::string::npos ? text.size() : end + 1;
        const std::string_view line(text.data() + at, end - at);
        if (line.starts_with('[')) {
            const std::size_t close = line.find("] ");
            registry.sections.emplace_back(
                std::string(line.substr(1, close == std::string_view::npos ? 0 : close - 1)), "");
            current = &registry.sections.back().second;
        }
        current->append(line);
        at = end;
    }
    return registry;
}

bool is_game_key(std::string_view key) {
    if (!key.starts_with("Software\\\\")) {
        return false;
    }
    return std::ranges::none_of(kSystemKeys, [&](std::string_view system) {
        return key == system || key.starts_with(std::string(system) + "\\\\");
    });
}

// Adds `from`'s game keys that `to` lacks to `to`.
void merge_registry(const fs::path& from, const fs::path& to) {
    std::error_code error;
    if (!fs::is_regular_file(from, error) || !fs::is_regular_file(to, error)) {
        return;
    }
    const Registry source = parse_registry(read_text(from));
    const Registry target = parse_registry(read_text(to));
    std::set<std::string> present;
    for (const auto& [key, text] : target.sections) {
        present.insert(key);
    }
    std::string added;
    std::size_t count = 0;
    for (const auto& [key, text] : source.sections) {
        if (is_game_key(key) && !present.contains(key)) {
            added += text.ends_with("\n\n") ? text : text + "\n";
            ++count;
        }
    }
    if (count == 0) {
        return;
    }
    std::string merged = read_text(to);
    if (!merged.ends_with("\n\n")) {
        merged += '\n';
    }
    merged += added;
    const fs::path partial = fs::path(to) += ".part";
    {
        std::ofstream out(partial, std::ios::binary | std::ios::trunc);
        out << merged;
    }
    fs::rename(partial, to, error);
    lucent::info("prefix", "{} registry keys from {} added to {}", count, from.string(),
                 to.string());
}

std::size_t registry_sections(const fs::path& prefix) {
    return parse_registry(read_text(prefix / "user.reg")).sections.size();
}

} // namespace

void adopt_app_prefixes(const fs::path& prefixes, const fs::path& shared,
                        const std::string& user_name) {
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
        const auto richest = std::ranges::max_element(apps, {}, registry_sections);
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
        merge_registry(app / "user.reg", shared / "user.reg");
        fs::remove_all(app, error);
        lucent::info("prefix", "folded app {}'s prefix into {}", origin, shared.string());
    }
    if (fs::is_directory(prefixes, error) && fs::is_empty(prefixes, error)) {
        fs::remove(prefixes, error);
    }
    const fs::path users = shared / "drive_c" / "users";
    if (!user_name.empty() && user_name != kProtonUser &&
        fs::is_directory(users / kProtonUser, error) && !fs::is_symlink(users / user_name, error) &&
        fs::is_directory(users / user_name, error)) {
        merge_files(users / user_name, users / kProtonUser, user_name);
    }
}

WinePrefix::WinePrefix(fs::path root, std::string user_name)
    : root_(std::move(root)), user_name_(std::move(user_name)) {
}

WinePrefix WinePrefix::shared(const fs::path& data_dir, std::string user_name) {
    WinePrefix prefix(data_dir / "prefix", std::move(user_name));
    adopt_app_prefixes(data_dir / "prefixes", prefix.root_, prefix.user_name_);
    return prefix;
}

bool WinePrefix::has_microsoft_mscoree() const {
    const std::filesystem::path mscoree =
        root_ / "drive_c" / "windows" / "system32" / "mscoree.dll";
    return std::filesystem::is_regular_file(mscoree) && !is_wine_file(mscoree);
}

bool WinePrefix::needs_update(const std::filesystem::path& wine) const {
    const std::filesystem::path inf =
        wine.parent_path().parent_path() / "share" / "wine" / "wine.inf";
    struct stat info{};
    if (::stat(inf.c_str(), &info) != 0) {
        return false;
    }
    std::ifstream stamp(root_ / ".update-timestamp");
    std::string recorded;
    stamp >> recorded;
    return !recorded.starts_with("disable") && recorded != std::to_string(info.st_mtime);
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
    const fs::path users = root_ / "drive_c" / "users";
    std::error_code error;
    const fs::path user = fs::is_directory(users / kProtonUser, error) || user_name_.empty()
                              ? users / kProtonUser
                              : users / user_name_;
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
