#pragma once

#include "cloud/cloud_service.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string_view>

namespace fumarole::cloud {

// One dated copy of files about to be replaced or deleted: `cloud/<cloud path>` for the cloud's
// copy, `local/<cloud path>` for this machine's, with Steam's listing at that moment in
// `listing.vdf`. Nothing is written until the first file.
class CloudBackup {
  public:
    // Under `dir/<UTC time>-change<n>`.
    CloudBackup(const std::filesystem::path& dir, std::uint32_t app_id,
                const CloudListing& listing);

    // The listing alone; the first kept file writes it too.
    void write_listing();
    void keep_cloud(const CloudFile& file, std::string_view contents);
    void keep_local(std::string_view cloud_path, const std::filesystem::path& local);

    const std::filesystem::path& dir() const {
        return dir_;
    }
    std::size_t files() const {
        return files_;
    }

  private:
    std::filesystem::path dir_;
    std::uint32_t app_id_;
    const CloudListing& listing_;
    std::size_t files_ = 0;
    bool listed_ = false;
};

// Copies the app's whole cloud, every persisted file, into `dir`; read-only on the cloud.
std::size_t back_up(CloudService& service, std::uint32_t app_id, const std::filesystem::path& dir);

} // namespace fumarole::cloud
