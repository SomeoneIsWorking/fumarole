#include "content/install_store.h"

#include "fs/atomic_file.h"
#include "fs/read_file.h"
#include "kv/key_values.h"

#include <lucent/log.h>

#include <algorithm>
#include <iterator>

#include <fstream>
#include <sstream>
#include <stdexcept>

namespace fumarole::content {

namespace {

constexpr const char* kFactsKey = "steam";
constexpr const char* kStateKey = "AppState";

void add_text(kv::Node& node, const char* key, const std::string& value) {
    if (!value.empty()) {
        node.add(key, value);
    }
}

SteamFacts read_facts(const kv::Node& node) {
    SteamFacts facts;
    facts.install_dir = node.text("installdir");
    facts.oslist = node.text("oslist");
    facts.valve_tool = node.text("valvetool");
    facts.owner = kv::number_of<std::uint64_t>(node.text("owner"));
    if (const kv::Node* shared = node.find("shared")) {
        for (const kv::Node& depot : shared->children) {
            facts.shared.push_back({kv::number_of<std::uint32_t>(depot.key),
                                    kv::number_of<std::uint32_t>(depot.value)});
        }
    }
    return facts;
}

kv::Node facts_node(const SteamFacts& facts) {
    kv::Node node;
    node.key = kFactsKey;
    node.add("installdir", facts.install_dir);
    node.add("oslist", facts.oslist);
    add_text(node, "valvetool", facts.valve_tool);
    node.add("owner", std::to_string(facts.owner));
    if (!facts.shared.empty()) {
        kv::Node shared;
        shared.key = "shared";
        for (const SharedDepot& depot : facts.shared) {
            shared.add(std::to_string(depot.depot_id), std::to_string(depot.app_id));
        }
        node.children.push_back(std::move(shared));
    }
    return node;
}

} // namespace

std::optional<InstallRecord> preferred_build(std::vector<InstallRecord> builds) {
    for (const std::string& wanted : {host_os(), std::string("windows")}) {
        const auto found = std::ranges::find_if(builds, [&](const InstallRecord& record) {
            return record.platform.os == wanted;
        });
        if (found != builds.end()) {
            return std::move(*found);
        }
    }
    if (builds.empty()) {
        return std::nullopt;
    }
    return std::move(builds.front());
}

InstallStore::InstallStore(std::filesystem::path data_dir) : dir_(std::move(data_dir)) {
    move_one_build_records();
}

std::filesystem::path InstallStore::app_dir(std::uint32_t app_id) const {
    return dir_ / "installed" / std::to_string(app_id);
}

std::filesystem::path InstallStore::record_path(std::uint32_t app_id, std::string_view os) const {
    return app_dir(app_id) / (std::string(os) + ".vdf");
}

void InstallStore::move_one_build_records() const {
    std::vector<std::filesystem::path> flat;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(dir_ / "installed", error)) {
        if (entry.is_regular_file() && entry.path().extension() == ".vdf") {
            flat.push_back(entry.path());
        }
    }
    for (const std::filesystem::path& path : flat) {
        const std::optional<InstallRecord> record = read_record(path);
        if (!record || record->app_id == 0 || record->platform.os.empty()) {
            throw std::runtime_error(path.string() + " is not an install record");
        }
        const std::filesystem::path moved = record_path(record->app_id, record->platform.os);
        std::filesystem::create_directories(moved.parent_path());
        std::filesystem::rename(path, moved);
        lucent::info("install", "app {}: record moved to {}", record->app_id, moved.string());
    }
}

std::filesystem::path InstallStore::manifest_path(std::uint32_t depot_id,
                                                  std::uint64_t manifest_id) const {
    return dir_ / "manifests" /
           (std::to_string(depot_id) + "_" + std::to_string(manifest_id) + ".manifest");
}

std::optional<InstallRecord> InstallStore::load(std::uint32_t app_id, std::string_view os) const {
    return read_record(record_path(app_id, os));
}

std::vector<InstallRecord> InstallStore::builds(std::uint32_t app_id) const {
    std::vector<std::filesystem::path> paths;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(app_dir(app_id), error)) {
        if (entry.is_regular_file() && entry.path().extension() == ".vdf") {
            paths.push_back(entry.path());
        }
    }
    std::ranges::sort(paths);
    std::vector<InstallRecord> records;
    for (const std::filesystem::path& path : paths) {
        if (std::optional<InstallRecord> record = read_record(path)) {
            records.push_back(std::move(*record));
        }
    }
    return records;
}

std::vector<InstallRecord> InstallStore::all() const {
    std::vector<std::uint32_t> apps;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(dir_ / "installed", error)) {
        const std::uint32_t app_id = kv::number_of<std::uint32_t>(entry.path().filename().string());
        if (entry.is_directory() && app_id != 0) {
            apps.push_back(app_id);
        }
    }
    std::ranges::sort(apps);
    std::vector<InstallRecord> records;
    for (std::uint32_t app_id : apps) {
        std::ranges::move(builds(app_id), std::back_inserter(records));
    }
    return records;
}

std::optional<InstallRecord> InstallStore::read_record(const std::filesystem::path& path) {
    if (!std::filesystem::exists(path)) {
        return std::nullopt;
    }
    kv::Node root = kv::parse_text(fs::read_file(path));
    const kv::Node* install = root.find("install");
    if (install == nullptr) {
        throw std::runtime_error(path.string() + " is not an install record");
    }
    InstallRecord record;
    record.app_id = kv::number_of<std::uint32_t>(install->text("appid"));
    record.name = install->text("name");
    record.path = std::string(install->text("path"));
    record.platform.os = install->text("os");
    record.platform.arch = install->text("arch");
    record.platform.language = install->text("language");
    record.build_id = install->text("buildid");
    record.complete = install->text("state") == "installed";
    if (const kv::Node* depots = install->find("depots")) {
        for (const kv::Node& depot : depots->children) {
            InstalledDepot entry;
            entry.depot_id = kv::number_of<std::uint32_t>(depot.key);
            entry.manifest_id = kv::number_of<std::uint64_t>(depot.text("manifest"));
            entry.size = kv::number_of<std::uint64_t>(depot.text("size"));
            entry.oslist = depot.text("oslist");
            entry.dlc_app_id = kv::number_of<std::uint32_t>(depot.text("dlcappid"));
            record.depots.push_back(std::move(entry));
        }
    }
    if (const kv::Node* facts = install->find(kFactsKey)) {
        record.facts = read_facts(*facts);
    }
    if (const kv::Node* state = install->find(kStateKey)) {
        record.steam_state = *state;
    }
    record.moving_to = std::string(install->text("movingto"));
    record.moved_from = std::string(install->text("movedfrom"));
    return record;
}

void InstallStore::save(const InstallRecord& record) const {
    kv::Node install;
    install.key = "install";
    install.add("appid", std::to_string(record.app_id));
    install.add("name", record.name);
    install.add("path", record.path.string());
    install.add("os", record.platform.os);
    install.add("arch", record.platform.arch);
    install.add("language", record.platform.language);
    install.add("buildid", record.build_id);
    install.add("state", record.complete ? "installed" : "installing");
    kv::Node depots;
    depots.key = "depots";
    for (const InstalledDepot& depot : record.depots) {
        kv::Node entry;
        entry.key = std::to_string(depot.depot_id);
        entry.add("manifest", std::to_string(depot.manifest_id));
        entry.add("size", std::to_string(depot.size));
        add_text(entry, "oslist", depot.oslist);
        if (depot.dlc_app_id != 0) {
            entry.add("dlcappid", std::to_string(depot.dlc_app_id));
        }
        depots.children.push_back(std::move(entry));
    }
    install.children.push_back(std::move(depots));
    add_text(install, "movingto", record.moving_to.string());
    add_text(install, "movedfrom", record.moved_from.string());
    if (record.facts.known()) {
        install.children.push_back(facts_node(record.facts));
    }
    if (record.in_steam()) {
        kv::Node state = record.steam_state;
        state.key = kStateKey;
        install.children.push_back(std::move(state));
    }
    kv::Node root;
    root.children.push_back(std::move(install));

    std::filesystem::path path = record_path(record.app_id, record.platform.os);
    std::filesystem::create_directories(path.parent_path());
    fs::write_file_atomically(path, kv::write_text(root), fs::kSharedFile);
}

void InstallStore::forget(std::uint32_t app_id, std::string_view os) const {
    std::filesystem::remove(record_path(app_id, os));
    std::error_code error;
    if (std::filesystem::is_empty(app_dir(app_id), error)) {
        std::filesystem::remove(app_dir(app_id), error);
    }
}

std::unique_ptr<fs::FileLock> InstallStore::lock(std::uint32_t app_id) const {
    std::filesystem::create_directories(dir_ / "installed");
    auto lock = std::make_unique<fs::FileLock>(
        dir_ / "installed" / (std::to_string(app_id) + ".lock"), std::try_to_lock);
    if (!lock->held()) {
        throw std::runtime_error("another fumarole is working on app " + std::to_string(app_id));
    }
    return lock;
}

void InstallStore::save_manifest(const Manifest& manifest) const {
    std::filesystem::path path = manifest_path(manifest.depot_id(), manifest.manifest_id());
    std::filesystem::create_directories(path.parent_path());
    fs::write_file_atomically(path, manifest.serialize(), fs::kSharedFile);
}

bool InstallStore::has_manifest(std::uint32_t depot_id, std::uint64_t manifest_id) const {
    return std::filesystem::exists(manifest_path(depot_id, manifest_id));
}

std::optional<Manifest> InstallStore::load_manifest(std::uint32_t depot_id,
                                                    std::uint64_t manifest_id) const {
    if (!has_manifest(depot_id, manifest_id)) {
        return std::nullopt;
    }
    std::string bytes = fs::read_file(manifest_path(depot_id, manifest_id));
    return Manifest::parse(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()));
}

} // namespace fumarole::content
