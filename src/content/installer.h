#pragma once

#include "account/session.h"
#include "content/depot_download.h"
#include "content/depots.h"
#include "content/install_progress.h"
#include "content/install_store.h"
#include "content/installs.h"
#include "kv/key_values.h"

#include <cstdint>
#include <filesystem>
#include <optional>

namespace fumarole::content {

struct InstallRequest {
    std::uint32_t app_id = 0;
    // An empty OS is the installed build's, else the host's.
    Platform platform;
    // Install directory; defaults to where the build is, fumarole's or Steam's install of it, else
    // its place in `library`.
    std::optional<std::filesystem::path> path;
    // The Steam library a new install goes to; defaults to the one chosen for new installs, else
    // Steam's own first. Without Steam it is <apps root>/<os>/<installdir>.
    std::optional<std::filesystem::path> library;
    // A folder a new install gets a folder of its own in, when `library` is not set.
    std::optional<std::filesystem::path> into;
    // Something fumarole needs for itself, which goes under the apps root.
    bool for_fumarole = false;
    // An update: throws when the build is not installed.
    bool only_installed = false;
    // Where a copy of the game within reach is asked for its chunks (`NearbySource`); or empty.
    std::string nearby;
    ReportProgress progress;

    [[nodiscard]] bool placed() const {
        return path || library || into;
    }
};

// A file of a build and the depot build that holds it.
struct DepotFile {
    // Relative to the install, with `/` between folders.
    std::string name;
    std::uint32_t depot_id = 0;
    std::uint64_t manifest_id = 0;
};

struct InstallReport {
    InstallRecord record;
    SteamView steam = SteamView::None;
    DownloadStats totals;
    double seconds = 0;
};

// `fumarole install`: picks the app's depots, fetches keys, request codes and manifests, downloads
// each depot into the install directory and records the result for verify, update and Steam. Each
// OS's build is its own install; installing one leaves the others alone.
class Installer {
  public:
    Installer(account::Session& session, const Installs& installs, std::filesystem::path apps_root);

    InstallReport install(const InstallRequest& requested);
    // Fetches and stores each manifest of `record`'s depots the store lacks, as an install would,
    // so a build fumarole did not install (the Steam client's) can be verified. `app_info` is the
    // app's "appinfo" node.
    void store_manifests(const InstallRecord& record, const kv::Node& app_info) const;
    // The files `names` of `record`'s build as its depots hold them, into `dir`; the install only
    // lends the parts that are the same. Throws when a depot no longer gives one.
    std::vector<DepotFile> fetch_files(const InstallRecord& record, const kv::Node& app_info,
                                       const std::vector<std::string>& names,
                                       const std::filesystem::path& dir) const;

  private:
    // The build the request is about as it is installed now, by fumarole or by Steam.
    std::optional<InstallRecord> installed(const InstallRequest& request,
                                           const kv::Node& app_info) const;
    std::filesystem::path folder_for(const InstallRequest& request, const InstallRecord& record,
                                     const std::optional<InstallRecord>& previous,
                                     const kv::Node& app_info) const;
    // Throws when the files in `record.path` are not the installer's to change now.
    void check_folder(const InstallRecord& record) const;
    // Where a build goes when it has no recorded folder; each OS has its own.
    std::filesystem::path default_path(const kv::Node& app_info, const std::string& os) const;
    // Downloads `depots` into `dir`, reporting progress for `progress_app_id`.
    DownloadStats fetch(const std::vector<DepotChoice>& depots, const std::filesystem::path& dir,
                        const InstallRequest& request, std::uint32_t progress_app_id,
                        NearbySource* nearby = nullptr) const;
    // The app's shared-install depots into their source app's install (`Steamworks Shared`), whose
    // record keeps every shared depot any game asked for.
    void install_shared(const kv::Node& app_info, const InstallRequest& request,
                        const account::Licences& licences) const;

    account::Session& session_;
    const Installs& installs_;
    const InstallStore& store_;
    std::filesystem::path apps_root_;
};

} // namespace fumarole::content
