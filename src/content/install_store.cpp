#include "content/install_store.h"

#include "fs/atomic_file.h"
#include "fs/read_file.h"
#include "kv/key_values.h"

#include <lucent/log.h>

#include <algorithm>
#include <iterator>

#include <charconv>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace fumarole::content {

namespace {

template <class Number> Number number_of(std::string_view text) {
    Number value = 0;
    std::from_chars(text.data(), text.data() + text.size(), value);
    return value;
}

kv::Node leaf(std::string key, std::string value) {
    kv::Node node;
    node.key = std::move(key);
    node.value = std::move(value);
    return node;
}

} // namespace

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
    if (!os.empty()) {
        return read_record(record_path(app_id, os));
    }
    std::vector<InstallRecord> all = builds(app_id);
    for (const std::string& wanted : {host_os(), std::string("windows")}) {
        auto found = std::ranges::find_if(all, [&](const InstallRecord& record) {
            return record.platform.os == wanted;
        });
        if (found != all.end()) {
            return std::move(*found);
        }
    }
    if (all.empty()) {
        return std::nullopt;
    }
    return std::move(all.front());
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
        const std::uint32_t app_id = number_of<std::uint32_t>(entry.path().filename().string());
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
    record.app_id = number_of<std::uint32_t>(install->text("appid"));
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
            entry.depot_id = number_of<std::uint32_t>(depot.key);
            entry.manifest_id = number_of<std::uint64_t>(depot.text("manifest"));
            entry.size = number_of<std::uint64_t>(depot.text("size"));
            record.depots.push_back(entry);
        }
    }
    return record;
}

void InstallStore::save(const InstallRecord& record) const {
    kv::Node install;
    install.key = "install";
    install.children.push_back(leaf("appid", std::to_string(record.app_id)));
    install.children.push_back(leaf("name", record.name));
    install.children.push_back(leaf("path", record.path.string()));
    install.children.push_back(leaf("os", record.platform.os));
    install.children.push_back(leaf("arch", record.platform.arch));
    install.children.push_back(leaf("language", record.platform.language));
    install.children.push_back(leaf("buildid", record.build_id));
    install.children.push_back(leaf("state", record.complete ? "installed" : "installing"));
    kv::Node depots;
    depots.key = "depots";
    for (const InstalledDepot& depot : record.depots) {
        kv::Node entry;
        entry.key = std::to_string(depot.depot_id);
        entry.children.push_back(leaf("manifest", std::to_string(depot.manifest_id)));
        entry.children.push_back(leaf("size", std::to_string(depot.size)));
        depots.children.push_back(std::move(entry));
    }
    install.children.push_back(std::move(depots));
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

void InstallStore::save_manifest(const Manifest& manifest) const {
    std::filesystem::path path = manifest_path(manifest.depot_id(), manifest.manifest_id());
    std::filesystem::create_directories(path.parent_path());
    fs::write_file_atomically(path, manifest.serialize(), fs::kSharedFile);
}

std::optional<Manifest> InstallStore::load_manifest(std::uint32_t depot_id,
                                                    std::uint64_t manifest_id) const {
    std::filesystem::path path = manifest_path(depot_id, manifest_id);
    if (!std::filesystem::exists(path)) {
        return std::nullopt;
    }
    std::string bytes = fs::read_file(path);
    return Manifest::parse(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()));
}

} // namespace fumarole::content
