#pragma once

#include "account/session.h"
#include "content/depot_download.h"
#include "content/depots.h"
#include "content/install_store.h"
#include "kv/key_values.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>

namespace fumarole::content {

// Where an install is: bytes of the app in place over all its depots, kept ones included.
struct InstallProgress {
    std::uint32_t app_id = 0;
    std::uint64_t bytes_done = 0;
    std::uint64_t bytes_total = 0;
    // Fetch rate of the depot now downloading, bytes a second.
    double bytes_per_second = 0;
};

struct InstallRequest {
    std::uint32_t app_id = 0;
    // An empty OS is the recorded install's, else the host's.
    Platform platform;
    // Install directory; defaults to the recorded one, else <apps root>/<os>/<installdir>.
    std::optional<std::filesystem::path> path;
    // Called about once a second while depots download.
    std::function<void(const InstallProgress&)> progress;
};

struct InstallReport {
    InstallRecord record;
    DownloadStats totals;
    double seconds = 0;
};

// `fumarole install`: picks the app's depots, fetches keys, request codes and manifests, downloads
// each depot into the install directory and records the result for verify and update. Each OS's
// build is its own install; installing one leaves the others alone.
class Installer {
  public:
    Installer(account::Session& session, const InstallStore& store,
              std::filesystem::path apps_root);

    InstallReport install(const InstallRequest& requested);
    // Fetches and stores each manifest of `record`'s depots the store lacks, as an install would,
    // so a build fumarole did not install (the Steam client's) can be verified. `app_info` is the
    // app's "appinfo" node.
    void store_manifests(const InstallRecord& record, const kv::Node& app_info) const;

  private:
    // Where a build goes when it has no recorded folder; each OS has its own.
    std::filesystem::path default_path(const kv::Node& app_info, const std::string& os) const;
    // Downloads `depots` into `dir`, reporting progress for `progress_app_id`.
    DownloadStats fetch(const std::vector<DepotChoice>& depots, const std::filesystem::path& dir,
                        const InstallRequest& request, std::uint32_t progress_app_id) const;
    // The app's shared-install depots into their source app's install (`Steamworks Shared`), whose
    // record keeps every shared depot any game asked for.
    void install_shared(const kv::Node& app_info, const InstallRequest& request,
                        const account::Licences& licences) const;

    account::Session& session_;
    const InstallStore& store_;
    std::filesystem::path apps_root_;
};

} // namespace fumarole::content
