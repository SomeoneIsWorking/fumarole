#include "content/installs.h"

#include "account/licences.h"
#include "account/product_info.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <utility>

namespace fumarole::content {

namespace {

// "SteamPlay 2.0 Manifests", the app whose info maps games to Valve's compatibility tools.
constexpr std::uint32_t kSteamPlayAppId = 891390;

std::uint64_t build_number(const std::string& build_id) {
    return kv::number_of<std::uint64_t>(build_id);
}

} // namespace

Installs::Installs(InstallStore store, SteamLibraries libraries)
    : store_(std::move(store)), libraries_(std::move(libraries)) {
}

std::optional<InstallRecord> Installs::current(InstallRecord record) const {
    std::error_code error;
    if (!record.moving_to.empty()) {
        // Stopped between the folder's move and the record of it.
        if (!std::filesystem::exists(record.path, error) &&
            std::filesystem::exists(record.moving_to, error)) {
            record.path = record.moving_to;
        }
        return record;
    }
    if (!record.complete) {
        return record;
    }
    const std::optional<std::filesystem::path> library = libraries_.holding(record.path);
    if (!library) {
        return record;
    }
    const std::optional<SteamInstall> steam = read_steam_install(*library, record.app_id);
    if (!record.in_steam()) {
        // Builds only go up, so a manifest behind the record is one Steam has yet to be told of.
        if (!steam || !steam->fully_installed() || !same_folder(steam->path, record.path) ||
            !same_build(record, *steam) ||
            build_number(steam->build_id) < build_number(record.build_id)) {
            return record;
        }
    } else if (!steam || (steam->fully_installed() && !same_build(record, *steam))) {
        return std::nullopt;
    }
    if (!steam->fully_installed()) {
        record.complete = false;
        return record;
    }
    std::vector<InstalledDepot> depots = steam->depots;
    for (InstalledDepot& depot : depots) {
        const auto known =
            std::ranges::find(record.depots, depot.depot_id, &InstalledDepot::depot_id);
        if (known != record.depots.end()) {
            depot.oslist = known->oslist;
        }
    }
    record.depots = std::move(depots);
    record.path = steam->path;
    record.build_id = steam->build_id;
    record.steam_state = steam->state;
    return record;
}

std::optional<InstallRecord> Installs::load(std::uint32_t app_id, std::string_view os) const {
    if (os.empty()) {
        return preferred_build(builds(app_id));
    }
    std::optional<InstallRecord> record = store_.load(app_id, os);
    return record ? current(std::move(*record)) : std::nullopt;
}

std::vector<InstallRecord> Installs::builds(std::uint32_t app_id) const {
    std::vector<InstallRecord> found;
    for (InstallRecord& recorded : store_.builds(app_id)) {
        if (std::optional<InstallRecord> record = current(std::move(recorded))) {
            found.push_back(std::move(*record));
        }
    }
    return found;
}

std::vector<InstallRecord> Installs::all() const {
    std::vector<InstallRecord> found;
    for (InstallRecord& recorded : store_.all()) {
        if (std::optional<InstallRecord> record = current(std::move(recorded))) {
            found.push_back(std::move(*record));
        }
    }
    return found;
}

std::vector<SteamInstall> Installs::steam_only() const {
    const std::vector<InstallRecord> own = all();
    std::vector<SteamInstall> found = libraries_.installed();
    std::erase_if(found, [&own](const SteamInstall& install) {
        return std::ranges::any_of(own, [&install](const InstallRecord& known) {
            return known.app_id == install.app_id && same_folder(known.path, install.path);
        });
    });
    return found;
}

std::optional<InstallRecord> Installs::steams(std::uint32_t app_id, std::string_view os,
                                              const kv::Node& app_info) const {
    const std::optional<SteamInstall> install = libraries_.find(app_id);
    if (!install || !install->fully_installed()) {
        return std::nullopt;
    }
    InstallRecord record = record_of(*install, app_info);
    return os.empty() || record.platform.os == os ? std::optional(std::move(record)) : std::nullopt;
}

void Installs::describe(InstallRecord& record, const kv::Node& app_info,
                        account::Session& session) const {
    for (InstalledDepot& depot : record.depots) {
        if (const kv::Node* entry = app_info.path("depots/" + std::to_string(depot.depot_id))) {
            depot.oslist = entry->text("config/oslist");
            depot.dlc_app_id = kv::number_of<std::uint32_t>(entry->text("dlcappid"));
        }
    }
    const std::string_view folder = app_info.text("config/installdir");
    record.facts.install_dir = folder.empty() ? app_info.text("common/name") : folder;
    record.facts.oslist = account::app_oslist(app_info);
    record.facts.valve_tool = valve_tool(record.app_id, record.facts.oslist, session);
    record.facts.owner = session.steam_id();
    record.facts.shared = shared_depots(app_info, record.platform);
}

std::string Installs::valve_tool(std::uint32_t app_id, const std::string& systems,
                                 account::Session& session) const {
    if (libraries_.all().empty() || host_os() != "linux" || !names_os(systems, "linux") ||
        !names_os(systems, "windows")) {
        return {};
    }
    const std::map<std::uint32_t, kv::Node> infos =
        account::ProductInfo(session.client()).apps(std::array<std::uint32_t, 1>{kSteamPlayAppId});
    const auto info = infos.find(kSteamPlayAppId);
    if (info == infos.end()) {
        return {};
    }
    return std::string(
        info->second.text("extended/app_mappings/" + std::to_string(app_id) + "/tool"));
}

std::size_t Installs::forget_gone(std::uint32_t app_id, std::string_view os) const {
    std::size_t gone = 0;
    for (const InstallRecord& recorded : store_.builds(app_id)) {
        if ((os.empty() || recorded.platform.os == os) && !current(recorded)) {
            store_.forget(app_id, recorded.platform.os);
            ++gone;
        }
    }
    return gone;
}

std::map<std::uint32_t, std::string> Installs::install_scripts(const InstallRecord& record) const {
    std::map<std::uint32_t, std::string> scripts;
    for (const InstalledDepot& depot : record.depots) {
        const std::optional<Manifest> manifest =
            store_.load_manifest(depot.depot_id, depot.manifest_id);
        if (!manifest) {
            // Steam installed it: its record names the script.
            if (const std::string_view listed =
                    record.steam_state.text("InstallScripts/" + std::to_string(depot.depot_id));
                !listed.empty()) {
                scripts.emplace(depot.depot_id, listed);
            }
            continue;
        }
        const auto script = std::ranges::find_if(manifest->files(), [](const FileMapping& file) {
            return (file.flags() & kFileFlagInstallScript) != 0;
        });
        if (script != manifest->files().end()) {
            scripts.emplace(depot.depot_id, script->filename());
        }
    }
    return scripts;
}

} // namespace fumarole::content
