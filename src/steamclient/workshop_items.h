#pragma once

#include "steamclient/callbacks.h"
#include "steamclient/connection.h"
#include "steamclient/steam_types.h"
#include "workshop/item_store.h"

#include <lucent/worker.h>

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace fumarole::steamclient {

struct DownloadedBytes {
    std::uint64_t done = 0;
    std::uint64_t total = 0;
};

// A single file uploaded to Steam (a Workshop file or preview, a leaderboard attachment) as a
// UGCDownload brought it here.
struct UploadedFile {
    AppId app = 0;
    std::string name;
    std::uint64_t size = 0;
    std::uint64_t owner = 0;
    std::filesystem::path path;
};

// The running app's Workshop items as the game sees them: the record the host's sync left before
// the launch, then what the game subscribes to and downloads itself. Downloads run on a thread of
// their own and post what Steam posts.
class WorkshopItems {
  public:
    WorkshopItems(const std::filesystem::path& data_dir, AppId app_id, Connection& connection,
                  Callbacks& callbacks);
    ~WorkshopItems();
    WorkshopItems(const WorkshopItems&) = delete;
    WorkshopItems& operator=(const WorkshopItems&) = delete;

    // Ends the downloads. Idempotent.
    void stop();

    // Without those switched off on this device unless `disabled_too`.
    std::vector<workshop::StoredItem> subscribed(bool disabled_too = false);
    // EItemState bits.
    std::uint32_t state(std::uint64_t item);
    std::optional<workshop::StoredItem> find(std::uint64_t item);
    std::string path(const workshop::StoredItem& item) const;
    std::optional<DownloadedBytes> downloading(std::uint64_t item);

    // What Steam now holds: the item is subscribed (and gets downloaded) or no longer is. Files of
    // one no longer subscribed stay until the next launch, as the game may have them open.
    void subscribed_to(std::uint64_t item);
    void unsubscribed_from(std::uint64_t item);
    // Downloads the item in the background; DownloadItemResult_t follows.
    void download(std::uint64_t item);

    // Downloads an uploaded file and completes `call` with RemoteStorageDownloadUGCResult_t.
    void download_file(SteamAPICall call, std::uint64_t file,
                       std::optional<std::filesystem::path> to);
    std::optional<UploadedFile> file(std::uint64_t file);

  private:
    void run_downloads(const lucent::StopToken& stop);
    void queue(std::function<void(const lucent::StopToken&)> task);
    // On the download thread: brings the item here and returns the EResult.
    int bring(std::uint64_t item, const lucent::StopToken& stop);
    UploadedFile bring_file(std::uint64_t file, const std::optional<std::filesystem::path>& to);

    workshop::ItemStore store_;
    AppId app_id_;
    Connection& connection_;
    Callbacks& callbacks_;
    std::mutex mutex_;
    std::condition_variable queued_;
    std::map<std::uint64_t, workshop::StoredItem> items_;
    std::map<std::uint64_t, DownloadedBytes> downloading_;
    std::map<std::uint64_t, UploadedFile> files_;
    std::deque<std::function<void(const lucent::StopToken&)>> tasks_;
    bool stopping_ = false;
    lucent::Worker downloads_;
};

} // namespace fumarole::steamclient
