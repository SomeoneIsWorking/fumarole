#pragma once

#include "account/session.h"
#include "net/http_client.h"
#include "workshop/item_store.h"
#include "workshop/published_files.h"

#include <lucent/worker.h>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace fumarole::workshop {

// Where a sync is: the item being downloaded and the bytes of all items it fetches.
struct SyncProgress {
    std::uint64_t item = 0;
    std::string title;
    std::uint64_t bytes_done = 0;
    std::uint64_t bytes_total = 0;
    double bytes_per_second = 0;
};

struct SyncOptions {
    // Called about once a second while an item downloads.
    std::function<void(const SyncProgress&)> progress;
    // Called on the caller's thread about ten times a second while an item downloads, and before
    // each item; false ends the sync.
    std::function<bool()> meanwhile;
    unsigned workers = 16;
    lucent::StopToken stop;
};

struct FailedItem {
    std::uint64_t item = 0;
    std::string title;
    std::string reason;
};

struct SyncReport {
    // Every subscribed item as it now is on this device.
    std::vector<StoredItem> items;
    std::vector<std::uint64_t> downloaded;
    std::vector<std::uint64_t> removed;
    std::vector<FailedItem> failed;
    // Ended by `stop` or `meanwhile` with items still to download.
    bool stopped = false;
};

// Brings one app's Workshop folder to the account's subscriptions: new and changed items are
// downloaded, items no longer subscribed are removed. An item that fails is reported and the
// others go on; the next sync resumes it.
class ItemSync {
  public:
    ItemSync(account::Session& session, ItemStore store, std::uint32_t app_id);

    // `subscribed` may be a part of the subscriptions (`complete` false): the others stay as
    // they are.
    SyncReport run(const SubscribedItems& subscribed, const SyncOptions& options = {});
    // Records the subscriptions and Steam's versions and removes what is no longer subscribed,
    // without downloading. While another process syncs the app, its record is left as it is.
    SyncReport record(const SubscribedItems& subscribed);

  private:
    // As `record`, with the folder's lock held.
    SyncReport settle(const SubscribedItems& subscribed);
    // Whether the app has neither subscriptions nor a folder left by earlier ones.
    bool nothing_to_do(const SubscribedItems& subscribed) const;
    void download(const PublishedFileDetails& details, StoredItem& item,
                  const std::function<void(std::uint64_t done, double rate)>& progress,
                  const SyncOptions& options);
    void download_file(const PublishedFileDetails& details, const StoredItem& item);
    void download_depot(std::uint64_t manifest, const std::filesystem::path& dir,
                        const std::function<void(std::uint64_t done, double rate)>& progress,
                        const SyncOptions& options);
    // The depot that holds the app's items; asked of Steam once.
    std::uint32_t workshop_depot();

    account::Session& session_;
    std::uint32_t app_id_;
    ItemStore store_;
    net::HttpClient files_;
    std::uint32_t depot_ = 0;
};

} // namespace fumarole::workshop
