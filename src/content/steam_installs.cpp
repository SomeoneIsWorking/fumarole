#include "content/steam_installs.h"

#include "content/platform.h"
#include "fs/read_file.h"

#include <algorithm>
#include <charconv>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace fumarole::content {

namespace {

// appmanifest StateFlags: StateFullyInstalled.
constexpr unsigned kFullyInstalled = 4;

template <class Number> Number number_of(std::string_view text) {
    Number value = 0;
    std::from_chars(text.data(), text.data() + text.size(), value);
    return value;
}

// The OS an oslist names when it names exactly one.
std::optional<std::string> one_os(std::string_view oslist) {
    if (oslist.empty() || oslist.find(',') != std::string_view::npos) {
        return std::nullopt;
    }
    return std::string(oslist);
}

// Each root's libraries, the root itself first; a library two roots list is kept once.
std::vector<std::filesystem::path> libraries(const std::vector<std::filesystem::path>& roots) {
    std::vector<std::filesystem::path> found;
    const auto add = [&found](const std::filesystem::path& library) {
        std::error_code error;
        std::filesystem::path canonical = std::filesystem::canonical(library, error);
        if (error) {
            return;
        }
        if (std::ranges::find(found, canonical) == found.end()) {
            found.push_back(std::move(canonical));
        }
    };
    for (const std::filesystem::path& root : roots) {
        add(root);
        std::filesystem::path folders = root / "steamapps" / "libraryfolders.vdf";
        if (!std::filesystem::is_regular_file(folders)) {
            continue;
        }
        kv::Node listed = kv::parse_text(fs::read_file(folders));
        if (const kv::Node* entries = listed.find("libraryfolders")) {
            for (const kv::Node& entry : entries->children) {
                if (std::string_view path = entry.text("path"); !path.empty()) {
                    add(std::filesystem::path(std::string(path)));
                }
            }
        }
    }
    return found;
}

// The install `manifest` (an appmanifest in `library`) records, when Steam fully installed it.
std::optional<SteamInstall> read_install(const std::filesystem::path& manifest,
                                         const std::filesystem::path& library) {
    kv::Node root = kv::parse_text(fs::read_file(manifest));
    const kv::Node* state = root.find("AppState");
    if (state == nullptr ||
        (number_of<unsigned>(state->text("StateFlags")) & kFullyInstalled) == 0) {
        return std::nullopt;
    }
    SteamInstall install;
    install.app_id = number_of<std::uint32_t>(state->text("appid"));
    install.name = std::string(state->text("name"));
    install.path = library / "steamapps" / "common" / std::string(state->text("installdir"));
    install.build_id = std::string(state->text("buildid"));
    if (const kv::Node* depots = state->find("InstalledDepots")) {
        for (const kv::Node& depot : depots->children) {
            install.depots.push_back({number_of<std::uint32_t>(depot.key),
                                      number_of<std::uint64_t>(depot.text("manifest")),
                                      number_of<std::uint64_t>(depot.text("size"))});
        }
    }
    return install;
}

} // namespace

std::optional<SteamInstall>
find_steam_install(std::uint32_t app_id, const std::vector<std::filesystem::path>& steam_roots) {
    const std::string manifest_name = "appmanifest_" + std::to_string(app_id) + ".acf";
    for (const std::filesystem::path& library : libraries(steam_roots)) {
        std::filesystem::path manifest = library / "steamapps" / manifest_name;
        if (!std::filesystem::is_regular_file(manifest)) {
            continue;
        }
        if (std::optional<SteamInstall> install = read_install(manifest, library)) {
            install->app_id = app_id;
            return install;
        }
    }
    return std::nullopt;
}

std::vector<SteamInstall> steam_installs(const std::vector<std::filesystem::path>& steam_roots) {
    std::vector<SteamInstall> found;
    for (const std::filesystem::path& library : libraries(steam_roots)) {
        std::error_code error;
        for (const auto& entry :
             std::filesystem::directory_iterator(library / "steamapps", error)) {
            const std::string name = entry.path().filename().string();
            if (!name.starts_with("appmanifest_") || !name.ends_with(".acf")) {
                continue;
            }
            std::optional<SteamInstall> install = read_install(entry.path(), library);
            if (install && install->app_id != 0 &&
                std::ranges::none_of(found, [&install](const SteamInstall& known) {
                    return known.app_id == install->app_id;
                })) {
                found.push_back(std::move(*install));
            }
        }
    }
    return found;
}

InstallRecord record_of(const SteamInstall& install, const kv::Node& app_info) {
    InstallRecord record;
    record.app_id = install.app_id;
    record.name = install.name;
    record.path = install.path;
    record.build_id = install.build_id;
    record.complete = true;
    record.depots = install.depots;
    for (const InstalledDepot& depot : install.depots) {
        const kv::Node* entry = app_info.path("depots/" + std::to_string(depot.depot_id));
        if (entry == nullptr) {
            continue;
        }
        if (std::optional<std::string> os = one_os(entry->text("config/oslist"))) {
            record.platform.os = std::move(*os);
            if (std::string_view arch = entry->text("config/osarch"); !arch.empty()) {
                record.platform.arch = std::string(arch);
            }
            return record;
        }
    }
    record.platform.os = one_os(app_info.text("common/oslist")).value_or(host_os());
    return record;
}

} // namespace fumarole::content
