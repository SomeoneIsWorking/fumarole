#include "content/steam_installs.h"

#include "account/licences.h"
#include "content/platform.h"
#include "fs/read_file.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace fumarole::content {

namespace {

// appmanifest StateFlags.
constexpr unsigned kFullyInstalled = 0x4;
constexpr unsigned kUpdateRunning = 0x100;
constexpr unsigned kUpdatePaused = 0x200;
constexpr unsigned kUpdateStarted = 0x400;

// What Steam writes of its last download, which a build fumarole fetched did not have.
constexpr std::array<std::string_view, 7> kTransferKeys = {"UpdateResult",
                                                           "BytesToDownload",
                                                           "BytesDownloaded",
                                                           "BytesToStage",
                                                           "BytesStaged",
                                                           "TargetBuildID",
                                                           "FullValidateAfterNextUpdate"};

unsigned state_flags(const kv::Node& state) {
    return kv::number_of<unsigned>(state.text("StateFlags"));
}

// The OS an oslist names when it names exactly one.
std::optional<std::string> one_os(std::string_view oslist) {
    if (oslist.empty() || oslist.find(',') != std::string_view::npos) {
        return std::nullopt;
    }
    return std::string(oslist);
}

// The "UserConfig" or "MountedConfig" of a build in `language`, over what `before` had.
kv::Node config_block(std::string key, const kv::Node* before, const std::string& language) {
    kv::Node block;
    block.key = std::move(key);
    block.add("language", language);
    if (before != nullptr) {
        for (const kv::Node& child : before->children) {
            if (block.find(child.key) == nullptr) {
                block.children.push_back(child);
            }
        }
    }
    return block;
}

kv::Node depots_block(const std::vector<InstalledDepot>& depots) {
    kv::Node block;
    block.key = "InstalledDepots";
    for (const InstalledDepot& depot : depots) {
        kv::Node entry;
        entry.key = std::to_string(depot.depot_id);
        entry.add("manifest", std::to_string(depot.manifest_id));
        entry.add("size", std::to_string(depot.size));
        if (depot.dlc_app_id != 0) {
            entry.add("dlcappid", std::to_string(depot.dlc_app_id));
        }
        block.children.push_back(std::move(entry));
    }
    return block;
}

} // namespace

bool SteamInstall::fully_installed() const {
    return (state_flags(state) & kFullyInstalled) != 0;
}

bool SteamInstall::update_started() const {
    return (state_flags(state) & (kUpdateRunning | kUpdatePaused | kUpdateStarted)) != 0;
}

std::filesystem::path common_folder(const std::filesystem::path& library) {
    return library / "steamapps" / "common";
}

std::filesystem::path steam_manifest_path(const std::filesystem::path& library,
                                          std::uint32_t app_id) {
    return library / "steamapps" / ("appmanifest_" + std::to_string(app_id) + ".acf");
}

std::optional<SteamInstall> read_steam_install(const std::filesystem::path& library,
                                               std::uint32_t app_id) {
    const std::filesystem::path manifest = steam_manifest_path(library, app_id);
    if (!std::filesystem::is_regular_file(manifest)) {
        return std::nullopt;
    }
    const kv::Node root = kv::parse_text(fs::read_file(manifest));
    const kv::Node* state = root.find("AppState");
    if (state == nullptr) {
        return std::nullopt;
    }
    SteamInstall install;
    install.app_id = app_id;
    install.name = std::string(state->text("name"));
    install.library = library;
    install.path = common_folder(library) / std::string(state->text("installdir"));
    install.build_id = std::string(state->text("buildid"));
    install.state = *state;
    if (const kv::Node* depots = state->find("InstalledDepots")) {
        for (const kv::Node& node : depots->children) {
            InstalledDepot depot;
            depot.depot_id = kv::number_of<std::uint32_t>(node.key);
            depot.manifest_id = kv::number_of<std::uint64_t>(node.text("manifest"));
            depot.size = kv::number_of<std::uint64_t>(node.text("size"));
            depot.dlc_app_id = kv::number_of<std::uint32_t>(node.text("dlcappid"));
            install.depots.push_back(std::move(depot));
        }
    }
    return install;
}

std::vector<SteamInstall> steam_installs_in(const std::filesystem::path& library) {
    constexpr std::string_view kPrefix = "appmanifest_";
    std::vector<std::uint32_t> apps;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(library / "steamapps", error)) {
        const std::string name = entry.path().filename().string();
        if (name.starts_with(kPrefix) && name.ends_with(".acf")) {
            apps.push_back(kv::number_of<std::uint32_t>(name.substr(kPrefix.size())));
        }
    }
    std::ranges::sort(apps);
    std::vector<SteamInstall> installs;
    for (const std::uint32_t app_id : apps) {
        if (std::optional<SteamInstall> install = read_steam_install(library, app_id)) {
            installs.push_back(std::move(*install));
        }
    }
    return installs;
}

InstallRecord record_of(const SteamInstall& install, const kv::Node& app_info) {
    InstallRecord record;
    record.app_id = install.app_id;
    record.name = install.name;
    record.path = install.path;
    record.build_id = install.build_id;
    record.complete = install.fully_installed();
    record.depots = install.depots;
    record.steam_state = install.state;
    if (const std::string_view language = install.state.text("UserConfig/language");
        !language.empty()) {
        record.platform.language = std::string(language);
    }
    for (InstalledDepot& depot : record.depots) {
        const kv::Node* entry = app_info.path("depots/" + std::to_string(depot.depot_id));
        if (entry == nullptr) {
            continue;
        }
        depot.oslist = entry->text("config/oslist");
        if (std::optional<std::string> os = one_os(depot.oslist);
            os && record.platform.os.empty()) {
            record.platform.os = std::move(*os);
            if (std::string_view arch = entry->text("config/osarch"); !arch.empty()) {
                record.platform.arch = std::string(arch);
            }
        }
    }
    if (record.platform.os.empty()) {
        record.platform.os = one_os(account::app_oslist(app_info)).value_or(host_os());
    }
    return record;
}

bool same_build(const InstallRecord& record, const SteamInstall& install) {
    const auto installed = [&install](const InstalledDepot& depot) {
        return std::ranges::find(install.depots, depot.depot_id, &InstalledDepot::depot_id) !=
               install.depots.end();
    };
    const auto one_system = [](const InstalledDepot& depot) {
        return one_os(depot.oslist).has_value();
    };
    if (std::ranges::any_of(record.depots, one_system)) {
        return std::ranges::any_of(record.depots, [&](const InstalledDepot& depot) {
            return one_system(depot) && installed(depot);
        });
    }
    return std::ranges::any_of(record.depots, installed);
}

kv::Node app_state(const InstallRecord& record, const std::map<std::uint32_t, std::string>& scripts,
                   std::chrono::sys_seconds now) {
    const kv::Node& before = record.steam_state;
    const auto kept = [&before](std::string_view key, std::string otherwise) {
        const std::string_view value = before.text(key);
        return value.empty() || value == "0" ? std::move(otherwise) : std::string(value);
    };
    std::uint64_t size = 0;
    for (const InstalledDepot& depot : record.depots) {
        size += depot.size;
    }
    kv::Node state;
    state.key = "AppState";
    state.add("appid", std::to_string(record.app_id));
    state.add("universe", kept("universe", "1"));
    state.add("name", record.name);
    state.add("StateFlags", std::to_string(kFullyInstalled));
    state.add("installdir", record.facts.install_dir);
    state.add("LastUpdated", std::to_string(now.time_since_epoch().count()));
    state.add("LastPlayed", kept("LastPlayed", "0"));
    state.add("SizeOnDisk", std::to_string(size));
    state.add("StagingSize", "0");
    state.add("buildid", record.build_id);
    state.add("LastOwner", kept("LastOwner", std::to_string(record.facts.owner)));
    state.add("DownloadType", "0");
    state.add("AutoUpdateBehavior", kept("AutoUpdateBehavior", "0"));
    state.add("AllowOtherDownloadsWhileRunning", kept("AllowOtherDownloadsWhileRunning", "0"));
    state.add("ScheduledAutoUpdate", "0");
    state.children.push_back(depots_block(record.depots));
    if (!scripts.empty()) {
        kv::Node block;
        block.key = "InstallScripts";
        for (const auto& [depot, script] : scripts) {
            block.add(std::to_string(depot), script);
        }
        state.children.push_back(std::move(block));
    }
    if (!record.facts.shared.empty()) {
        kv::Node block;
        block.key = "SharedDepots";
        for (const SharedDepot& depot : record.facts.shared) {
            block.add(std::to_string(depot.depot_id), std::to_string(depot.app_id));
        }
        state.children.push_back(std::move(block));
    }
    for (const char* key : {"UserConfig", "MountedConfig"}) {
        state.children.push_back(
            config_block(key, before.find("UserConfig"), record.platform.language));
    }
    for (const kv::Node& child : before.children) {
        const bool replaced = state.find(child.key) != nullptr || child.key == "InstallScripts" ||
                              child.key == "SharedDepots" ||
                              std::ranges::find(kTransferKeys, child.key) != kTransferKeys.end();
        if (!replaced) {
            state.children.push_back(child);
        }
    }
    return state;
}

} // namespace fumarole::content
