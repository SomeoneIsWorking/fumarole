#include "cloud/cloud_sync.h"

#include "crypto/sha1.h"
#include "fs/atomic_file.h"
#include "fs/relative_path.h"
#include "kv/key_values.h"

#include <lucent/log.h>

#include <charconv>
#include <chrono>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

namespace fumarole::cloud {

namespace {

constexpr int kPersisted = 0;
constexpr int kDeleted = 2;

struct SyncedFile {
    std::string sha_hex;
    std::uint64_t timestamp = 0;
    std::uint32_t size = 0;
};

struct Record {
    std::uint64_t change_number = 0;
    std::map<std::string, SyncedFile> files;
};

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

Record load_record(const std::filesystem::path& path) {
    Record record;
    if (!std::filesystem::exists(path)) {
        return record;
    }
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    kv::Node root = kv::parse_text(text.str());
    const kv::Node* cloud = root.find("cloud");
    if (cloud == nullptr) {
        throw std::runtime_error(path.string() + " is not a cloud sync record");
    }
    record.change_number = number_of<std::uint64_t>(cloud->text("change_number"));
    if (const kv::Node* files = cloud->find("files")) {
        for (const kv::Node& file : files->children) {
            record.files[file.key] = SyncedFile{std::string(file.text("sha")),
                                                number_of<std::uint64_t>(file.text("timestamp")),
                                                number_of<std::uint32_t>(file.text("size"))};
        }
    }
    return record;
}

void save_record(const std::filesystem::path& path, const Record& record) {
    kv::Node cloud;
    cloud.key = "cloud";
    cloud.children.push_back(leaf("change_number", std::to_string(record.change_number)));
    kv::Node files;
    files.key = "files";
    for (const auto& [name, file] : record.files) {
        kv::Node entry;
        entry.key = name;
        entry.children.push_back(leaf("sha", file.sha_hex));
        entry.children.push_back(leaf("timestamp", std::to_string(file.timestamp)));
        entry.children.push_back(leaf("size", std::to_string(file.size)));
        files.children.push_back(std::move(entry));
    }
    cloud.children.push_back(std::move(files));
    kv::Node root;
    root.children.push_back(std::move(cloud));
    std::filesystem::create_directories(path.parent_path());
    fs::write_file_atomically(path, kv::write_text(root), fs::kPrivateFile);
}

void write_cloud_file(const std::filesystem::path& path, const std::string& contents,
                      std::uint64_t timestamp) {
    std::filesystem::create_directories(path.parent_path());
    fs::write_file_atomically(path, contents, fs::kPrivateFile);
    std::filesystem::last_write_time(
        path, std::chrono::clock_cast<std::chrono::file_clock>(
                  std::chrono::sys_seconds(std::chrono::seconds(timestamp))));
}

SyncedFile synced(const CloudFile& file) {
    return SyncedFile{crypto::to_hex(file.sha), file.timestamp, file.size};
}

} // namespace

SyncReport CloudSync::pull() {
    Record record = load_record(storage_.cloud_record());
    CloudListing listing = service_.list(app_id_);
    SyncReport report;
    report.change_number = listing.change_number;
    report.listed = listing.files.size();
    for (const CloudFile& file : listing.files) {
        if ((file.platforms & kPlatformWindows) == 0 ||
            (file.persist_state != kPersisted && file.persist_state != kDeleted)) {
            ++report.skipped;
            continue;
        }
        std::filesystem::path local = storage_.remote_dir() / fs::relative_path(file.path);
        auto known = record.files.find(file.path);
        bool exists = std::filesystem::is_regular_file(local);
        std::string local_sha = exists ? crypto::to_hex(crypto::sha1_file(local)) : std::string();
        std::string cloud_sha = crypto::to_hex(file.sha);
        // Unchanged here: the file is as last synced, or absent and never synced.
        bool unchanged = known != record.files.end() ? local_sha == known->second.sha_hex : !exists;
        bool cloud_changed = known == record.files.end() || known->second.sha_hex != cloud_sha;

        if (file.persist_state == kDeleted) {
            if (exists && unchanged) {
                std::filesystem::remove(local);
                ++report.removed;
                lucent::info("cloud", "{}: deleted in the cloud, removed here", file.path);
            }
            record.files.erase(file.path);
            continue;
        }
        if (exists && local_sha == cloud_sha) {
            record.files[file.path] = synced(file);
            ++report.current;
            continue;
        }
        if (!unchanged) {
            if (cloud_changed) {
                ++report.conflicts;
                lucent::warn("cloud",
                             "{}: changed here and in the cloud since the last sync; kept the "
                             "local file, cloud copy not fetched",
                             file.path);
            } else {
                ++report.kept_local;
                lucent::info("cloud", "{}: changed here, not uploaded (upload is off)", file.path);
            }
            continue;
        }
        write_cloud_file(local, service_.download(app_id_, file), file.timestamp);
        record.files[file.path] = synced(file);
        ++report.downloaded;
        lucent::info("cloud", "{}: downloaded, {} bytes", file.path, file.size);
    }
    record.change_number = listing.change_number;
    save_record(storage_.cloud_record(), record);
    lucent::info("cloud",
                 "app {}: cloud change {}, {} files listed: {} downloaded, {} current, {} kept "
                 "local, {} conflicts, {} removed, {} skipped",
                 app_id_, report.change_number, report.listed, report.downloaded, report.current,
                 report.kept_local, report.conflicts, report.removed, report.skipped);
    return report;
}

std::size_t back_up(CloudService& service, std::uint32_t app_id, const std::filesystem::path& dir) {
    CloudListing listing = service.list(app_id);
    kv::Node files;
    files.key = "files";
    std::size_t copied = 0;
    for (const CloudFile& file : listing.files) {
        kv::Node entry;
        entry.key = file.path;
        entry.children.push_back(leaf("sha", crypto::to_hex(file.sha)));
        entry.children.push_back(leaf("timestamp", std::to_string(file.timestamp)));
        entry.children.push_back(leaf("size", std::to_string(file.size)));
        entry.children.push_back(leaf("platforms", std::to_string(file.platforms)));
        entry.children.push_back(leaf("persist_state", std::to_string(file.persist_state)));
        files.children.push_back(std::move(entry));
        if (file.persist_state != kPersisted) {
            continue;
        }
        write_cloud_file(dir / "files" / fs::relative_path(file.path),
                         service.download(app_id, file), file.timestamp);
        ++copied;
    }
    kv::Node listing_node;
    listing_node.key = "listing";
    listing_node.children.push_back(leaf("app_id", std::to_string(app_id)));
    listing_node.children.push_back(leaf("change_number", std::to_string(listing.change_number)));
    listing_node.children.push_back(std::move(files));
    kv::Node root;
    root.children.push_back(std::move(listing_node));
    std::filesystem::create_directories(dir);
    fs::write_file_atomically(dir / "listing.vdf", kv::write_text(root), fs::kPrivateFile);
    lucent::info("cloud", "app {}: backed up {} of {} listed files to {}", app_id, copied,
                 listing.files.size(), dir.string());
    return copied;
}

} // namespace fumarole::cloud
