#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace fumarole::userdata {

// One app's files for the signed-in account under fumarole's data directory, laid out like
// Steam's `userdata/<account>/<app>`: `local` is the app's user data folder, `remote` holds its
// Steam Cloud files and `cloud.vdf` records what was last synced with the cloud.
class AppUserData {
  public:
    AppUserData(const std::filesystem::path& data_dir, std::uint32_t app_id)
        : root_(data_dir / "userdata" / std::to_string(app_id)), local_(root_ / "local"),
          remote_(root_ / "remote"), cloud_record_(root_ / "cloud.vdf") {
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

  private:
    std::filesystem::path root_;
    std::filesystem::path local_;
    std::filesystem::path remote_;
    std::filesystem::path cloud_record_;
};

} // namespace fumarole::userdata
