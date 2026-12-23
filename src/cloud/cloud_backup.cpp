#include "cloud/cloud_backup.h"

#include "cloud/cloud_file_io.h"
#include "crypto/hex.h"
#include "crypto/sha1.h"
#include "fs/atomic_file.h"
#include "fs/relative_path.h"
#include "kv/key_values.h"

#include <lucent/log.h>

#include <chrono>
#include <format>

namespace fumarole::cloud {

namespace {

kv::Node leaf(std::string key, std::string value) {
    kv::Node node;
    node.key = std::move(key);
    node.value = std::move(value);
    return node;
}

std::string utc_stamp() {
    auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    return std::format("{:%Y%m%dT%H%M%SZ}", now);
}

} // namespace

CloudBackup::CloudBackup(const std::filesystem::path& dir, std::uint32_t app_id,
                         const CloudListing& listing)
    : dir_(dir / (utc_stamp() + "-change" + std::to_string(listing.change_number))),
      app_id_(app_id), listing_(listing) {
}

void CloudBackup::write_listing() {
    if (listed_) {
        return;
    }
    listed_ = true;
    kv::Node files;
    files.key = "files";
    for (const CloudFile& file : listing_.files) {
        kv::Node entry;
        entry.key = file.path;
        entry.children.push_back(leaf("sha", crypto::to_hex(file.sha)));
        entry.children.push_back(leaf("timestamp", std::to_string(file.timestamp)));
        entry.children.push_back(leaf("size", std::to_string(file.size)));
        entry.children.push_back(leaf("platforms", std::to_string(file.platforms)));
        entry.children.push_back(leaf("persist_state", std::to_string(file.persist_state)));
        files.children.push_back(std::move(entry));
    }
    kv::Node listing;
    listing.key = "listing";
    listing.children.push_back(leaf("app_id", std::to_string(app_id_)));
    listing.children.push_back(leaf("change_number", std::to_string(listing_.change_number)));
    listing.children.push_back(std::move(files));
    kv::Node root;
    root.children.push_back(std::move(listing));
    std::filesystem::create_directories(dir_);
    fs::write_file_atomically(dir_ / "listing.vdf", kv::write_text(root), fs::kPrivateFile);
}

void CloudBackup::keep_cloud(const CloudFile& file, std::string_view contents) {
    write_listing();
    write_cloud_file(dir_ / "cloud" / fs::relative_path(file.path), contents, file.timestamp);
    ++files_;
    lucent::info("cloud", "{}: cloud copy backed up to {}", file.path, dir_.string());
}

void CloudBackup::keep_local(std::string_view cloud_path, const std::filesystem::path& local) {
    write_listing();
    std::filesystem::path copy = dir_ / "local" / fs::relative_path(cloud_path);
    std::filesystem::create_directories(copy.parent_path());
    std::filesystem::copy_file(local, copy, std::filesystem::copy_options::overwrite_existing);
    ++files_;
    lucent::info("cloud", "{}: local copy backed up to {}", cloud_path, dir_.string());
}

std::size_t back_up(CloudService& service, std::uint32_t app_id, const std::filesystem::path& dir) {
    CloudListing listing = service.list(app_id);
    CloudBackup backup(dir, app_id, listing);
    backup.write_listing();
    for (const CloudFile& file : listing.files) {
        if (file.persist_state == kPersisted) {
            backup.keep_cloud(file, service.download(app_id, file));
        }
    }
    lucent::info("cloud", "app {}: backed up {} of {} listed files to {}", app_id, backup.files(),
                 listing.files.size(), backup.dir().string());
    return backup.files();
}

} // namespace fumarole::cloud
