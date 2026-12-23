#include "workshop/item_sync.h"

#include "account/product_info.h"
#include "content/depot_download.h"
#include "content/manifest_fetch.h"
#include "fs/atomic_file.h"
#include "fs/file_lock.h"
#include "fs/relative_path.h"
#include "workshop/uploaded_file.h"

#include <lucent/log.h>

#include <algorithm>
#include <charconv>
#include <map>
#include <set>
#include <stdexcept>

namespace fumarole::workshop {

namespace {

// Removes the files under `dir` an older version of the item left there.
void remove_unlisted(const std::filesystem::path& dir, const content::Manifest& manifest) {
    std::set<std::filesystem::path> listed;
    for (const content::FileMapping& file : manifest.files()) {
        listed.insert(dir / fs::relative_path(file.filename()));
    }
    std::vector<std::filesystem::path> stale;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(dir)) {
        if ((entry.is_symlink() || !entry.is_directory()) && !listed.contains(entry.path())) {
            stale.push_back(entry.path());
        }
    }
    for (const std::filesystem::path& path : stale) {
        std::filesystem::remove(path);
    }
}

} // namespace

ItemSync::ItemSync(account::Session& session, ItemStore store, std::uint32_t app_id)
    : session_(session), app_id_(app_id), store_(std::move(store)) {
}

SyncReport ItemSync::settle(const SubscribedItems& subscribed) {
    SyncReport report;
    std::map<std::uint64_t, StoredItem> before;
    for (StoredItem& item : store_.load()) {
        before.emplace(item.id, std::move(item));
    }
    for (const PublishedFileDetails& details : subscribed.items) {
        const auto known = before.find(details.publishedfileid());
        StoredItem item = stored_item(details, known == before.end() ? nullptr : &known->second);
        if (known != before.end()) {
            before.erase(known);
        }
        if (item.installed_content != 0 && !std::filesystem::exists(store_.item_path(item))) {
            item.installed_content = 0;
        }
        report.items.push_back(std::move(item));
    }
    for (auto& [id, item] : before) {
        if (!subscribed.complete) {
            report.items.push_back(std::move(item));
            continue;
        }
        std::filesystem::remove_all(store_.item_dir(id));
        report.removed.push_back(id);
        lucent::info("workshop", "app {}: item {} ({}) is no longer subscribed; removed", app_id_,
                     id, item.title);
    }
    store_.save(report.items);
    return report;
}

bool ItemSync::nothing_to_do(const SubscribedItems& subscribed) const {
    return subscribed.items.empty() && !std::filesystem::exists(store_.dir());
}

SyncReport ItemSync::record(const SubscribedItems& subscribed) {
    if (nothing_to_do(subscribed)) {
        return {};
    }
    std::filesystem::create_directories(store_.dir());
    const fs::FileLock lock(store_.dir() / "sync.lock", std::try_to_lock);
    if (!lock.held()) {
        SyncReport report;
        report.items = store_.load();
        return report;
    }
    return settle(subscribed);
}

SyncReport ItemSync::run(const SubscribedItems& subscribed, const SyncOptions& options) {
    if (nothing_to_do(subscribed)) {
        return {};
    }
    std::filesystem::create_directories(store_.dir());
    const fs::FileLock lock(store_.dir() / "sync.lock");
    SyncReport report = settle(subscribed);
    std::vector<const PublishedFileDetails*> wanted;
    std::uint64_t total = 0;
    for (const PublishedFileDetails& details : subscribed.items) {
        const ItemState state =
            std::ranges::find(report.items, details.publishedfileid(), &StoredItem::id)->state();
        if (state == ItemState::Missing || state == ItemState::Outdated) {
            wanted.push_back(&details);
            total += details.file_size();
        }
    }
    SyncOptions watched = options;
    watched.meanwhile = [&report, &options] {
        report.stopped = report.stopped || options.stop.stop_requested() ||
                         (options.meanwhile && !options.meanwhile());
        return !report.stopped;
    };
    std::uint64_t done_before = 0;
    for (const PublishedFileDetails* details : wanted) {
        if (!watched.meanwhile()) {
            break;
        }
        StoredItem& item =
            *std::ranges::find(report.items, details->publishedfileid(), &StoredItem::id);
        const auto tell = [&](std::uint64_t done, double rate) {
            if (options.progress) {
                options.progress({item.id, item.title, done_before + done, total, rate});
            }
        };
        try {
            tell(0, 0);
            // Not whole again until its download ends, whatever stops it.
            item.installed_content = 0;
            store_.save(report.items);
            download(*details, item, tell, watched);
            report.downloaded.push_back(item.id);
            lucent::info("workshop", "app {}: item {} ({}) downloaded, {} bytes", app_id_, item.id,
                         item.title, item.size);
        } catch (const std::exception& failure) {
            if (report.stopped || options.stop.stop_requested()) {
                report.stopped = true;
                break;
            }
            lucent::error("workshop", "app {}: item {} ({}): {}", app_id_, item.id, item.title,
                          failure.what());
            report.failed.push_back({item.id, item.title, failure.what()});
        }
        done_before += details->file_size();
        store_.save(report.items);
    }
    return report;
}

void ItemSync::download(const PublishedFileDetails& details, StoredItem& item,
                        const std::function<void(std::uint64_t, double)>& progress,
                        const SyncOptions& options) {
    const std::filesystem::path dir = store_.item_dir(item.id);
    const bool single_file = is_single_file(details);
    // A single file of another version, or an item that changed kind, shares nothing with this one.
    if (single_file || item.single_file) {
        std::filesystem::remove_all(dir);
    }
    item.single_file = single_file;
    std::filesystem::create_directories(dir);
    if (single_file) {
        download_file(details, item);
    } else {
        download_depot(details.hcontent_file(), dir, progress, options);
    }
    item.installed_content = item.content;
    item.size = details.file_size();
    item.updated = details.time_updated();
}

void ItemSync::download_file(const PublishedFileDetails& details, const StoredItem& item) {
    const std::string bytes = fetch_uploaded_file(files_, details.file_url(), details.file_size());
    StoredItem whole = item;
    whole.installed_content = item.content;
    fs::write_file_atomically(store_.item_path(whole), bytes, fs::kSharedFile);
}

void ItemSync::download_depot(std::uint64_t manifest_id, const std::filesystem::path& dir,
                              const std::function<void(std::uint64_t, double)>& progress,
                              const SyncOptions& options) {
    const content::DepotChoice depot{
        .depot_id = workshop_depot(), .key_app_id = app_id_, .manifest_id = manifest_id, .size = 0};
    content::ContentService service(session_.client());
    content::ServerPool servers(service.servers(session_.cell_id()), app_id_);
    const content::DepotKey key = service.depot_key(depot.key_app_id, depot.depot_id);
    const content::Manifest manifest = content::fetch_manifest(service, servers, depot, key);
    content::DepotDownload(manifest, key, dir, servers)
        .run(
            options.workers,
            [&progress](std::uint64_t done, std::uint64_t, double rate) {
                progress(done, rate);
            },
            options.stop, options.meanwhile);
    remove_unlisted(dir, manifest);
}

std::uint32_t ItemSync::workshop_depot() {
    if (depot_ == 0) {
        const kv::Node info = account::ProductInfo(session_.client()).app(app_id_);
        const std::string_view named = info.text("depots/workshopdepot");
        std::from_chars(named.data(), named.data() + named.size(), depot_);
        if (depot_ == 0) {
            depot_ = app_id_;
        }
    }
    return depot_;
}

} // namespace fumarole::workshop
