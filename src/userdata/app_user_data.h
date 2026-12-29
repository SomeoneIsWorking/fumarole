#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace fumarole::userdata {

// One app's files for the signed-in account under fumarole's data directory, laid out like
// Steam's `userdata/<account>/<app>`: `local` is the app's user data folder, `remote` holds its
// ISteamRemoteStorage files, `cloud.vdf` records what was last synced with the cloud and `backups`
// keeps a dated copy of every cloud or local file fumarole replaced or deleted; `launch.vdf` holds
// the client instance that signalled a running launch.
class AppUserData {
  public:
    AppUserData(const std::filesystem::path& data_dir, std::uint32_t app_id)
        : root_(data_dir / "userdata" / std::to_string(app_id)), local_(root_ / "local"),
          remote_(root_ / "remote"), cloud_record_(root_ / "cloud.vdf"),
          backups_(root_ / "backups"), launch_record_(root_ / "launch.vdf") {
    }

    const std::filesystem::path& local_dir() const {
        return local_;
    }
    const std::filesystem::path& remote_dir() const {
        return remote_;
    }
    const std::filesystem::path& cloud_record() const {
        return cloud_record_;
    }
    // Where a sync's downloads wait until all have arrived.
    std::filesystem::path cloud_incoming() const {
        return cloud_record_.parent_path() / "cloud-incoming";
    }
    const std::filesystem::path& backups_dir() const {
        return backups_;
    }
    const std::filesystem::path& launch_record() const {
        return launch_record_;
    }

  private:
    std::filesystem::path root_;
    std::filesystem::path local_;
    std::filesystem::path remote_;
    std::filesystem::path cloud_record_;
    std::filesystem::path backups_;
    std::filesystem::path launch_record_;
};

} // namespace fumarole::userdata
