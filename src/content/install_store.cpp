#include "content/install_store.h"

#include "fs/atomic_file.h"
#include "kv/key_values.h"

#include <charconv>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace fumarole::content {

namespace {

std::string read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream bytes;
    bytes << in.rdbuf();
    return bytes.str();
}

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
}

std::filesystem::path InstallStore::record_path(std::uint32_t app_id) const {
    return dir_ / "installed" / (std::to_string(app_id) + ".vdf");
}

std::filesystem::path InstallStore::manifest_path(std::uint32_t depot_id,
                                                  std::uint64_t manifest_id) const {
    return dir_ / "manifests" /
           (std::to_string(depot_id) + "_" + std::to_string(manifest_id) + ".manifest");
}

std::optional<InstallRecord> InstallStore::load(std::uint32_t app_id) const {
    std::filesystem::path path = record_path(app_id);
    if (!std::filesystem::exists(path)) {
        return std::nullopt;
    }
    kv::Node root = kv::parse_text(read_file(path));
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

    std::filesystem::path path = record_path(record.app_id);
    std::filesystem::create_directories(path.parent_path());
    fs::write_file_atomically(path, kv::write_text(root), fs::kSharedFile);
}

void InstallStore::forget(std::uint32_t app_id) const {
    std::filesystem::remove(record_path(app_id));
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
    std::string bytes = read_file(path);
    return Manifest::parse(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()));
}

} // namespace fumarole::content
