#include "cloud/cloud_sync.h"

#include "cloud/cloud_backup.h"
#include "cloud/cloud_file_io.h"
#include "crypto/hex.h"
#include "crypto/sha1.h"
#include "fs/atomic_file.h"
#include "fs/read_file.h"
#include "kv/key_values.h"

#include <lucent/log.h>
#include <lucent/text.h>

#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <string>

namespace fumarole::cloud {

namespace {

struct SyncedFile {
    std::string sha_hex;
    std::uint64_t timestamp = 0;
    std::uint32_t size = 0;
};

struct Record {
    std::uint64_t change_number = 0;
    std::map<std::string, SyncedFile> files;
};

enum class Action : std::uint8_t {
    kNone,
    kDownload,
    kRemoveHere,
    kUpload,
    kDeleteInCloud,
    kConflict
};

struct Entry {
    std::string path;
    std::filesystem::path local;
    std::uint32_t local_platforms = kPlatformAll;
    std::string local_sha;
    std::string recorded_sha;
    const CloudFile* cloud = nullptr;
    std::string cloud_sha;
    Action action = Action::kNone;
};

// Steam Cloud names a file case-insensitively and lists it lowercased; a game may create its save
// folder in any case. Entries, the record and the read-back all match by this key.
std::string cloud_key(std::string_view path) {
    return lucent::text::ascii_lower(path);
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
    record.change_number = kv::number_of<std::uint64_t>(cloud->text("change_number"));
    if (const kv::Node* files = cloud->find("files")) {
        for (const kv::Node& file : files->children) {
            record.files[cloud_key(file.key)] = SyncedFile{
                std::string(file.text("sha")), kv::number_of<std::uint64_t>(file.text("timestamp")),
                kv::number_of<std::uint32_t>(file.text("size"))};
        }
    }
    return record;
}

void save_record(const std::filesystem::path& path, const Record& record) {
    kv::Node cloud;
    cloud.key = "cloud";
    cloud.add("change_number", std::to_string(record.change_number));
    kv::Node files;
    files.key = "files";
    for (const auto& [name, file] : record.files) {
        kv::Node entry;
        entry.key = name;
        entry.add("sha", file.sha_hex);
        entry.add("timestamp", std::to_string(file.timestamp));
        entry.add("size", std::to_string(file.size));
        files.children.push_back(std::move(entry));
    }
    cloud.children.push_back(std::move(files));
    kv::Node root;
    root.children.push_back(std::move(cloud));
    std::filesystem::create_directories(path.parent_path());
    fs::write_file_atomically(path, kv::write_text(root), fs::kPrivateFile);
}

SyncedFile synced(const CloudFile& file) {
    return SyncedFile{crypto::to_hex(file.sha), file.timestamp, file.size};
}

// Steam's rule: the cloud changed only if its change number moved since the last sync, and then
// only the files whose SHA-1 differs from the record.
Action decide(const Entry& entry, bool cloud_moved, bool after_session) {
    if (entry.local_sha == entry.cloud_sha) {
        return Action::kNone;
    }
    if (entry.local_sha.empty() && !after_session) {
        return entry.cloud_sha.empty() ? Action::kNone : Action::kDownload;
    }
    bool local_changed = entry.local_sha != entry.recorded_sha;
    bool cloud_changed = cloud_moved && entry.cloud_sha != entry.recorded_sha;
    if (local_changed && !cloud_changed) {
        return entry.local_sha.empty() ? Action::kDeleteInCloud : Action::kUpload;
    }
    if (cloud_changed && !local_changed) {
        return entry.cloud_sha.empty() ? Action::kRemoveHere : Action::kDownload;
    }
    // Both changed, or neither by the record and still different: the record cannot say which
    // side is right.
    return Action::kConflict;
}

Action settle(const Entry& entry, Keep keep) {
    if (keep == Keep::kLocal) {
        return entry.local_sha.empty() ? Action::kDeleteInCloud : Action::kUpload;
    }
    return entry.cloud_sha.empty() ? Action::kRemoveHere : Action::kDownload;
}

} // namespace

SyncReport CloudSync::sync(const SyncOptions& options) {
    Record record = load_record(storage_.cloud_record());
    CloudListing listing = service_.list(app_id_);
    SyncReport report;
    report.change_number = listing.change_number;
    report.listed = listing.files.size();
    bool cloud_moved = listing.change_number != record.change_number;

    std::map<std::string, Entry> entries;
    for (const CloudFile& file : listing.files) {
        bool synced_here = (file.platforms & kPlatformWindows) != 0 &&
                           (file.persist_state == kPersisted || file.persist_state == kDeleted);
        if (!synced_here) {
            ++report.skipped;
            continue;
        }
        Entry& entry = entries[cloud_key(file.path)];
        entry.path = file.path;
        entry.cloud = &file;
        entry.cloud_sha = file.persist_state == kPersisted ? crypto::to_hex(file.sha) : "";
    }
    for (auto& [path, local] : paths_.local_files()) {
        Entry& entry = entries[cloud_key(path)];
        if (entry.path.empty()) {
            entry.path = path;
        }
        entry.local = local.path;
        entry.local_platforms = local.platforms;
    }
    for (const auto& [key, file] : record.files) {
        Entry& entry = entries[key];
        if (entry.path.empty()) {
            entry.path = key;
        }
        entry.recorded_sha = file.sha_hex;
    }

    std::vector<Entry*> conflicts;
    for (auto& [key, entry] : entries) {
        if (entry.local.empty()) {
            std::optional<std::filesystem::path> local = paths_.local_path(entry.path);
            if (!local) {
                ++report.skipped;
                continue;
            }
            entry.local = *local;
        }
        if (std::filesystem::is_regular_file(entry.local)) {
            entry.local_sha = crypto::to_hex(crypto::sha1_file(entry.local));
        }
        entry.action = decide(entry, cloud_moved, options.after_session);
        if (entry.action == Action::kNone && !entry.cloud_sha.empty()) {
            record.files[key] = synced(*entry.cloud);
            ++report.current;
        } else if (entry.action == Action::kNone) {
            record.files.erase(key);
        } else if (entry.action == Action::kConflict) {
            conflicts.push_back(&entry);
        }
    }

    if (!conflicts.empty() && !options.keep) {
        for (const Entry* entry : conflicts) {
            Conflict conflict{
                entry->path, 0,
                entry->cloud != nullptr && !entry->cloud_sha.empty() ? entry->cloud->timestamp : 0};
            if (!entry->local_sha.empty()) {
                conflict.local_time = file_timestamp(entry->local);
            }
            lucent::warn("cloud",
                         "{}: changed here (written {}) and in the cloud (written {}) since the "
                         "last sync; nothing synced until the player keeps local or cloud",
                         conflict.path, conflict.local_time, conflict.cloud_time);
            report.conflicts.push_back(std::move(conflict));
        }
        lucent::warn("cloud", "app {}: {} cloud conflicts, nothing synced", app_id_,
                     report.conflicts.size());
        return report;
    }
    if (!conflicts.empty()) {
        for (Entry* entry : conflicts) {
            entry->action = settle(*entry, *options.keep);
        }
        service_.report_conflict_resolution(app_id_, *options.keep == Keep::kLocal);
        lucent::info("cloud", "app {}: {} conflicts settled keeping the {} files", app_id_,
                     conflicts.size(), *options.keep == Keep::kLocal ? "local" : "cloud");
    }

    // Everything arrives beside the saves before one of them changes: a download that fails leaves
    // them as they were, and the next sync goes on with what came.
    const std::filesystem::path incoming = storage_.cloud_incoming();
    const auto arrived = [&incoming](const CloudFile& file) {
        return incoming / crypto::to_hex(file.sha);
    };
    std::map<std::string, const CloudFile*> wanted;
    for (const auto& [key, entry] : entries) {
        if (entry.action == Action::kDownload &&
            !std::filesystem::is_regular_file(arrived(*entry.cloud))) {
            wanted.emplace(entry.cloud->sha, entry.cloud);
        }
    }
    std::vector<const CloudFile*> downloads;
    for (const auto& [sha, file] : wanted) {
        downloads.push_back(file);
    }
    service_.download_all(app_id_, downloads,
                          [&arrived](const CloudFile& file, const std::string& contents) {
                              write_cloud_file(arrived(file), contents, file.timestamp);
                          });

    CloudBackup backup(storage_.backups_dir(), app_id_, listing);
    std::vector<Upload> uploads;
    std::vector<std::string> deletes;
    for (auto& [key, entry] : entries) {
        const std::string& path = entry.path;
        bool local_unsynced = !entry.local_sha.empty() && entry.local_sha != entry.recorded_sha;
        switch (entry.action) {
        case Action::kDownload:
            if (local_unsynced) {
                backup.keep_local(path, entry.local);
            }
            write_cloud_file(entry.local, fs::read_file(arrived(*entry.cloud)),
                             entry.cloud->timestamp);
            record.files[key] = synced(*entry.cloud);
            ++report.downloaded;
            lucent::info("cloud", "{}: downloaded, {} bytes", path, entry.cloud->size);
            break;
        case Action::kRemoveHere:
            if (local_unsynced) {
                backup.keep_local(path, entry.local);
            }
            std::filesystem::remove(entry.local);
            record.files.erase(key);
            ++report.removed_here;
            lucent::info("cloud", "{}: deleted in the cloud, removed here", path);
            break;
        case Action::kUpload:
        case Action::kDeleteInCloud:
            report.uploads_required = true;
            if (!options.upload) {
                ++report.not_uploaded;
                lucent::info("cloud", "{}: changed here, not uploaded (upload is off)", path);
                break;
            }
            if (entry.action == Action::kUpload) {
                std::uint32_t platforms =
                    entry.cloud != nullptr ? entry.cloud->platforms : entry.local_platforms;
                uploads.push_back(Upload{path, fs::read_file(entry.local),
                                         file_timestamp(entry.local), platforms});
            } else {
                deletes.push_back(path);
            }
            break;
        case Action::kNone:
        case Action::kConflict:
            break;
        }
    }

    if (!uploads.empty() || !deletes.empty()) {
        for (auto& [key, entry] : entries) {
            bool replaced =
                entry.action == Action::kUpload || entry.action == Action::kDeleteInCloud;
            if (replaced && !entry.cloud_sha.empty()) {
                backup.keep_cloud(*entry.cloud, service_.download(app_id_, *entry.cloud));
            }
        }
        service_.write(app_id_, options.build_id, uploads, deletes);
        CloudListing after = service_.list(app_id_);
        std::map<std::string, const CloudFile*> now;
        for (const CloudFile& file : after.files) {
            now[cloud_key(file.path)] = &file;
        }
        for (const Upload& upload : uploads) {
            auto found = now.find(cloud_key(upload.path));
            if (found == now.end() || found->second->persist_state != kPersisted ||
                found->second->sha != crypto::sha1(upload.contents)) {
                throw std::runtime_error("cloud file " + upload.path +
                                         " does not read back as uploaded");
            }
            record.files[cloud_key(upload.path)] = synced(*found->second);
            ++report.uploaded;
            lucent::info("cloud", "{}: read back from the cloud, SHA-1 {} matches", upload.path,
                         crypto::to_hex(found->second->sha));
        }
        for (const std::string& path : deletes) {
            auto found = now.find(cloud_key(path));
            if (found != now.end() && found->second->persist_state == kPersisted) {
                throw std::runtime_error("cloud file " + path +
                                         " is still listed after its delete");
            }
            record.files.erase(cloud_key(path));
            ++report.deleted_in_cloud;
        }
        report.change_number = after.change_number;
        report.uploads_completed = true;
    }
    record.change_number = report.change_number;
    save_record(storage_.cloud_record(), record);
    std::filesystem::remove_all(incoming);
    if (backup.files() > 0) {
        report.backup = backup.dir();
    }
    lucent::info("cloud",
                 "app {}: cloud change {}, {} files listed: {} current, {} downloaded, {} removed "
                 "here, {} uploaded, {} deleted in the cloud, {} not uploaded, {} skipped",
                 app_id_, report.change_number, report.listed, report.current, report.downloaded,
                 report.removed_here, report.uploaded, report.deleted_in_cloud, report.not_uploaded,
                 report.skipped);
    return report;
}

} // namespace fumarole::cloud
