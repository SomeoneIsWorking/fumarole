#pragma once

#include "account/session.h"
#include "net/http_client.h"

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace fumarole::cloud {

// One file in an app's Steam Cloud, as the changelist describes it.
struct CloudFile {
    // Path prefix (`%WinAppDataLocalLow%...` for Auto-Cloud, empty for ISteamRemoteStorage files)
    // and file name joined.
    std::string path;
    // Raw SHA-1 of the file's contents.
    std::string sha;
    std::uint64_t timestamp = 0;
    std::uint32_t size = 0;
    std::uint32_t platforms = 0;
    // ECloudStoragePersistState: 0 persisted, 1 forgotten, 2 deleted.
    int persist_state = 0;
};

inline constexpr int kPersisted = 0;
inline constexpr int kDeleted = 2;

struct CloudListing {
    std::uint64_t change_number = 0;
    std::vector<CloudFile> files;
};

// What another machine is doing with the app (ECloudPendingRemoteOperation).
struct PendingOperation {
    int operation = 0;
    std::string machine_name;
    std::uint32_t updated = 0;
};

// The ECloudPendingRemoteOperation name of `operation`.
const char* pending_operation_name(int operation);

// Steam's answer to a launch intent. `held`: Steam refused the launch for the pending operations
// (EResult TooManyPending), which only a launch intent that ignores them goes past.
struct LaunchIntent {
    bool held = false;
    std::vector<PendingOperation> pending;
};

// One file to upload: its cloud path, contents and last write time (Unix seconds).
struct Upload {
    std::string path;
    std::string contents;
    std::uint64_t timestamp = 0;
    std::uint32_t platforms = 0;
};

// The CM side of an app's Steam Cloud (`Cloud.*` service methods) for this client instance: the
// file list with Steam's change number, downloads and uploads from the URLs Steam hands out, and
// the launch and exit signals other devices see.
class CloudService {
  public:
    explicit CloudService(account::Session& session) : session_(session) {
    }

    CloudListing list(std::uint32_t app_id);
    // The file's contents, unzipped when Steam stores it compressed; throws unless the SHA-1
    // matches the listing.
    std::string download(std::uint32_t app_id, const CloudFile& file);
    // Each of `files` as `download` gives it, several fetched at once: a small file is mostly
    // waiting. `take` gets them on the calling thread, in no set order. Throws on the first
    // failure, files already taken staying taken.
    void download_all(std::uint32_t app_id, const std::vector<const CloudFile*>& files,
                      const std::function<void(const CloudFile&, std::string)>& take);

    // One upload batch: every file is sent and committed, every delete made, then the batch is
    // completed, failed if any step threw. Throws on the first failure.
    void write(std::uint32_t app_id, std::uint64_t build_id, const std::vector<Upload>& uploads,
               const std::vector<std::string>& deletes);

    LaunchIntent signal_launch_intent(std::uint32_t app_id, bool ignore_pending);
    void signal_exit_sync_done(std::uint32_t app_id, bool uploads_completed, bool uploads_required);
    void report_conflict_resolution(std::uint32_t app_id, bool chose_local_files);

  private:
    std::string download(net::HttpClient& http, std::uint32_t app_id, const CloudFile& file);
    void upload(std::uint32_t app_id, std::uint64_t batch_id, const Upload& file);

    account::Session& session_;
    net::HttpClient http_;
};

} // namespace fumarole::cloud
