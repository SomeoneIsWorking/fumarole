#pragma once

#include "cloud/cloud_service.h"
#include "userdata/app_user_data.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>

namespace fumarole::cloud {

struct SyncReport {
    std::uint64_t change_number = 0;
    std::size_t listed = 0;
    std::size_t downloaded = 0;
    std::size_t current = 0;
    // Changed here since the last sync and kept (upload is off).
    std::size_t kept_local = 0;
    // Changed both here and in the cloud since the last sync; the local file is kept.
    std::size_t conflicts = 0;
    std::size_t removed = 0;
    // Not synced to Windows, or forgotten.
    std::size_t skipped = 0;
};

// Brings an app's local cloud store (`AppUserData::remote_dir`) up to the cloud before the game
// starts, recording what was synced in `cloud.vdf`. Never writes to the cloud: a file changed
// locally since the last sync is kept, never overwritten.
class CloudSync {
  public:
    CloudSync(CloudService& service, std::uint32_t app_id, userdata::AppUserData storage)
        : service_(service), app_id_(app_id), storage_(std::move(storage)) {
    }

    SyncReport pull();

  private:
    CloudService& service_;
    std::uint32_t app_id_;
    userdata::AppUserData storage_;
};

// Copies the app's whole cloud, every listed file, into `dir` with the listing in
// `listing.vdf`; for keeping a copy before anything touches the local store.
std::size_t back_up(CloudService& service, std::uint32_t app_id, const std::filesystem::path& dir);

} // namespace fumarole::cloud
