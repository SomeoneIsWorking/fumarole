#include "steamclient/workshop_items.h"

#include "fs/atomic_file.h"
#include "fs/relative_path.h"
#include "net/http_client.h"
#include "workshop/item_sync.h"
#include "workshop/uploaded_file.h"

#include <lucent/log.h>
#include <lucent/text.h>

#include <chrono>
#include <exception>
#include <stdexcept>
#include <utility>

namespace fumarole::steamclient {

namespace {

// EItemState.
constexpr std::uint32_t kSubscribed = 1;
constexpr std::uint32_t kLegacyItem = 2;
constexpr std::uint32_t kInstalled = 4;
constexpr std::uint32_t kNeedsUpdate = 8;
constexpr std::uint32_t kDownloading = 16;
constexpr std::uint32_t kDisabledLocally = 64;

// The game is running: a few threads leave it the cores.
constexpr unsigned kDownloadWorkers = 4;

} // namespace

WorkshopItems::WorkshopItems(const std::filesystem::path& data_dir, AppId app_id,
                             Connection& connection, Callbacks& callbacks)
    : store_(data_dir, app_id), app_id_(app_id), connection_(connection), callbacks_(callbacks) {
    try {
        for (workshop::StoredItem& item : store_.load()) {
            items_.emplace(item.id, std::move(item));
        }
    } catch (const std::exception& failure) {
        lucent::error("steamclient", "Workshop items: {}", failure.what());
    }
    if (!items_.empty()) {
        lucent::info("steamclient", "{} Workshop items of app {} recorded in {}", items_.size(),
                     app_id_, store_.dir().string());
    }
}

WorkshopItems::~WorkshopItems() {
    stop();
}

void WorkshopItems::stop() {
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
        tasks_.clear();
    }
    queued_.notify_all();
    downloads_ = lucent::Worker();
}

std::vector<workshop::StoredItem> WorkshopItems::subscribed(bool disabled_too) {
    std::lock_guard lock(mutex_);
    std::vector<workshop::StoredItem> out;
    for (const auto& [id, item] : items_) {
        if (item.subscribed != 0 && (disabled_too || !item.disabled)) {
            out.push_back(item);
        }
    }
    return out;
}

std::optional<workshop::StoredItem> WorkshopItems::find(std::uint64_t item) {
    std::lock_guard lock(mutex_);
    const auto found = items_.find(item);
    return found != items_.end() ? std::optional(found->second) : std::nullopt;
}

std::uint32_t WorkshopItems::state(std::uint64_t item) {
    std::lock_guard lock(mutex_);
    std::uint32_t state = downloading_.contains(item) ? kDownloading : 0;
    const auto found = items_.find(item);
    if (found == items_.end()) {
        return state;
    }
    const workshop::StoredItem& known = found->second;
    state |= known.subscribed != 0 ? kSubscribed : 0;
    state |= known.single_file ? kLegacyItem : 0;
    state |= known.disabled ? kDisabledLocally : 0;
    switch (known.state()) {
    case workshop::ItemState::Installed:
        return state | kInstalled;
    case workshop::ItemState::Outdated:
        return state | kInstalled | kNeedsUpdate;
    case workshop::ItemState::Missing:
        return state | kNeedsUpdate;
    case workshop::ItemState::NoContent:
        return state;
    }
    return state;
}

std::string WorkshopItems::path(const workshop::StoredItem& item) const {
    return lucent::text::utf8(store_.item_path(item).lexically_normal().make_preferred());
}

std::optional<DownloadedBytes> WorkshopItems::downloading(std::uint64_t item) {
    std::lock_guard lock(mutex_);
    const auto found = downloading_.find(item);
    return found != downloading_.end() ? std::optional(found->second) : std::nullopt;
}

void WorkshopItems::subscribed_to(std::uint64_t item) {
    const auto now = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch());
    bool installed = false;
    {
        std::lock_guard lock(mutex_);
        workshop::StoredItem& known = items_[item];
        known.id = item;
        known.subscribed = static_cast<std::uint32_t>(now.count());
        installed = known.state() == workshop::ItemState::Installed;
    }
    callbacks_.post(kRemoteStoragePublishedFileSubscribed,
                    PublishedFileChangedPayload{item, app_id_});
    if (!installed) {
        download(item);
    }
}

void WorkshopItems::unsubscribed_from(std::uint64_t item) {
    {
        std::lock_guard lock(mutex_);
        const auto found = items_.find(item);
        if (found != items_.end()) {
            found->second.subscribed = 0;
        }
    }
    callbacks_.post(kRemoteStoragePublishedFileUnsubscribed,
                    PublishedFileChangedPayload{item, app_id_});
}

void WorkshopItems::download(std::uint64_t item) {
    {
        std::lock_guard lock(mutex_);
        if (!downloading_.try_emplace(item).second) {
            return;
        }
    }
    queue([this, item](const lucent::StopToken& stop) {
        const int result = bring(item, stop);
        std::optional<workshop::StoredItem> now;
        {
            std::lock_guard lock(mutex_);
            downloading_.erase(item);
            now = items_[item];
        }
        if (stop.stop_requested()) {
            return;
        }
        lucent::info("steamclient", "Workshop item {} downloaded -> EResult {}", item, result);
        if (result == cm::kResultOk) {
            callbacks_.post(kUgcItemInstalled,
                            UgcItemInstalledPayload{app_id_, item,
                                                    now->single_file ? now->installed_content : 0,
                                                    now->single_file ? 0 : now->installed_content});
        }
        callbacks_.post(kUgcDownloadItemResult, UgcDownloadItemPayload{app_id_, item, result});
    });
}

int WorkshopItems::bring(std::uint64_t item, const lucent::StopToken& stop) {
    try {
        workshop::PublishedFiles* files = connection_.published_files();
        account::Session* session = connection_.session();
        if (files == nullptr || session == nullptr) {
            return cm::kResultFail;
        }
        CPublishedFile_GetDetails_Request request;
        request.add_publishedfileids(item);
        workshop::SubscribedItems wanted;
        wanted.items = files->details(request);
        if (wanted.items.empty() || wanted.items.front().result() != cm::kResultOk) {
            return cm::kResultFileNotFound;
        }
        std::uint32_t subscribed = 0;
        {
            std::lock_guard lock(mutex_);
            subscribed = items_[item].subscribed;
        }
        wanted.items.front().set_time_subscribed(subscribed);
        workshop::SyncOptions options;
        options.workers = kDownloadWorkers;
        options.stop = stop;
        options.progress = [this, item](const workshop::SyncProgress& now) {
            std::lock_guard lock(mutex_);
            downloading_[item] = {now.bytes_done, now.bytes_total};
        };
        const workshop::SyncReport report =
            workshop::ItemSync(*session, store_, app_id_).run(wanted, options);
        std::lock_guard lock(mutex_);
        for (const workshop::StoredItem& stored : report.items) {
            if (stored.id == item) {
                items_[item] = stored;
            }
        }
        return report.failed.empty() && !report.stopped ? cm::kResultOk : cm::kResultFail;
    } catch (const std::exception& failure) {
        lucent::error("steamclient", "Workshop item {}: {}", item, failure.what());
        return cm::kResultFail;
    }
}

void WorkshopItems::download_file(SteamAPICall call, std::uint64_t file,
                                  std::optional<std::filesystem::path> to) {
    queue([this, call, file, to = std::move(to)](const lucent::StopToken& /*stop*/) {
        DownloadUgcPayload payload{};
        payload.result = cm::kResultFail;
        payload.file = file;
        try {
            const UploadedFile here = bring_file(file, to);
            payload.result = cm::kResultOk;
            payload.app = here.app;
            payload.size = static_cast<std::int32_t>(here.size);
            here.name.copy(payload.name, sizeof payload.name - 1);
            payload.owner = SteamId{here.owner};
        } catch (const std::exception& failure) {
            lucent::error("steamclient", "UGCDownload({}) failed: {}", file, failure.what());
        }
        lucent::info("steamclient", "UGCDownload({}) -> EResult {}, {} bytes", file, payload.result,
                     payload.size);
        callbacks_.complete_call(call, kRemoteStorageDownloadUgc, payload);
    });
}

UploadedFile WorkshopItems::bring_file(std::uint64_t file,
                                       const std::optional<std::filesystem::path>& to) {
    workshop::PublishedFiles* files = connection_.published_files();
    if (files == nullptr) {
        throw std::runtime_error("not signed in");
    }
    const CCloud_UserFile details = files->uploaded_file(app_id_, file);
    UploadedFile here{details.appid(), details.filename(), details.file_size(),
                      details.steamid_creator(),
                      to.value_or(store_.dir() / "ugc" / std::to_string(file))};
    // A handle's content never changes.
    std::error_code error;
    if (std::filesystem::file_size(here.path, error) != here.size || error) {
        net::HttpClient http;
        const std::string bytes = workshop::fetch_uploaded_file(http, details.url(), here.size);
        std::filesystem::create_directories(here.path.parent_path());
        fs::write_file_atomically(here.path, bytes, fs::kSharedFile);
    }
    std::lock_guard lock(mutex_);
    files_[file] = here;
    return here;
}

std::optional<UploadedFile> WorkshopItems::file(std::uint64_t file) {
    std::lock_guard lock(mutex_);
    const auto found = files_.find(file);
    return found != files_.end() ? std::optional(found->second) : std::nullopt;
}

void WorkshopItems::queue(std::function<void(const lucent::StopToken&)> task) {
    {
        std::lock_guard lock(mutex_);
        if (stopping_) {
            return;
        }
        tasks_.push_back(std::move(task));
        if (!downloads_.joinable()) {
            downloads_ = lucent::Worker([this](const lucent::StopToken& stop) {
                run_downloads(stop);
            });
        }
    }
    queued_.notify_all();
}

void WorkshopItems::run_downloads(const lucent::StopToken& stop) {
    while (true) {
        std::function<void(const lucent::StopToken&)> task;
        {
            std::unique_lock lock(mutex_);
            queued_.wait(lock, [this] {
                return stopping_ || !tasks_.empty();
            });
            if (stopping_) {
                return;
            }
            task = std::move(tasks_.front());
            tasks_.pop_front();
        }
        task(stop);
    }
}

} // namespace fumarole::steamclient
