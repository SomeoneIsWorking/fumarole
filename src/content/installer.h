#pragma once

#include "account/session.h"
#include "content/depot_download.h"
#include "content/depots.h"
#include "content/install_store.h"

#include <cstdint>
#include <filesystem>
#include <optional>

namespace fumarole::content {

struct InstallRequest {
    std::uint32_t app_id = 0;
    Platform platform;
    // Install directory; defaults to the recorded one, else <apps root>/<installdir>.
    std::optional<std::filesystem::path> path;
};

struct InstallReport {
    InstallRecord record;
    DownloadStats totals;
    double seconds = 0;
};

// `fumarole install`: picks the app's depots, fetches keys, request codes and manifests, downloads
// each depot into the install directory and records the result for verify and update.
class Installer {
  public:
    Installer(account::Session& session, const InstallStore& store,
              std::filesystem::path apps_root);

    InstallReport install(const InstallRequest& request);

  private:
    account::Session& session_;
    const InstallStore& store_;
    std::filesystem::path apps_root_;
};

} // namespace fumarole::content
