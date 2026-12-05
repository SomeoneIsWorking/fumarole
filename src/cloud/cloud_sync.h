#pragma once

#include "cloud/cloud_paths.h"
#include "cloud/cloud_service.h"
#include "userdata/app_user_data.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace fumarole::cloud {

// The player's answer to a conflict, for the whole app as Steam's dialog asks it.
enum class Keep : std::uint8_t { kLocal, kCloud };

struct SyncOptions {
    // Upload local changes and mirror local deletes to the cloud.
    bool upload = false;
    std::optional<Keep> keep;
    // The installed build, recorded with an upload batch.
    std::uint64_t build_id = 0;
    // The game has just run. Only then is a synced file missing here a delete to mirror; before a
    // session nothing deleted it (a new prefix), so it is downloaded again.
    bool after_session = false;
};

struct Conflict {
    std::string path;
    // Unix seconds; 0 where that side has no file.
    std::uint64_t local_time = 0;
    std::uint64_t cloud_time = 0;
};

struct SyncReport {
    std::uint64_t change_number = 0;
    std::size_t listed = 0;
    std::size_t current = 0;
    std::size_t downloaded = 0;
    std::size_t removed_here = 0;
    std::size_t uploaded = 0;
    std::size_t deleted_in_cloud = 0;
    // Changed here, not sent because upload is off.
    std::size_t not_uploaded = 0;
    // Not synced to Windows, forgotten, or under a root this machine has no folder for.
    std::size_t skipped = 0;
    // Changed both here and in the cloud; while any is unsettled nothing moves either way.
    std::vector<Conflict> conflicts;
    bool uploads_required = false;
    bool uploads_completed = false;
    // Where replaced or deleted copies went; empty if none.
    std::filesystem::path backup;
};

// Syncs an app's cloud files with this machine by Steam's rule, from the change number and per-file
// SHA-1 recorded in `cloud.vdf` at the last sync: a file changed only here is uploaded (a delete
// mirrored), one changed only in the cloud downloaded (or removed here), one changed on both sides
// is a conflict that only `SyncOptions::keep` settles. Every cloud or local copy about to be
// replaced or deleted is first kept in the app's backups.
class CloudSync {
  public:
    CloudSync(CloudService& service, std::uint32_t app_id, userdata::AppUserData storage,
              CloudPaths paths)
        : service_(service), app_id_(app_id), storage_(std::move(storage)),
          paths_(std::move(paths)) {
    }

    SyncReport sync(const SyncOptions& options);

  private:
    CloudService& service_;
    std::uint32_t app_id_;
    userdata::AppUserData storage_;
    CloudPaths paths_;
};

} // namespace fumarole::cloud
