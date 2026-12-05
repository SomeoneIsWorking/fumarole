#pragma once

#include "content/depots.h"
#include "content/manifest.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fumarole::content {

struct InstalledDepot {
    std::uint32_t depot_id = 0;
    std::uint64_t manifest_id = 0;
    std::uint64_t size = 0;
};

// What fumarole installed for one app; `complete` is false while an install is under way or was
// interrupted, which the next `install` resumes.
struct InstallRecord {
    std::uint32_t app_id = 0;
    std::string name;
    std::filesystem::path path;
    Platform platform;
    std::string build_id;
    bool complete = false;
    std::vector<InstalledDepot> depots;
};

// Install records, one per app and OS (`installed/<appid>/<os>.vdf`), and the clear-name manifests
// they point at (`manifests/<depot>_<manifest>.manifest`), under fumarole's data directory.
class InstallStore {
  public:
    // Moves records of the one-build layout (`installed/<appid>.vdf`) to their OS's name.
    explicit InstallStore(std::filesystem::path data_dir);

    // The app's build for `os`; an empty OS is the preferred build: the host's OS, else Windows,
    // else the first recorded.
    std::optional<InstallRecord> load(std::uint32_t app_id, std::string_view os) const;
    // Every recorded build of the app, by OS name.
    std::vector<InstallRecord> builds(std::uint32_t app_id) const;
    // Every recorded build of every app, by appid, then OS name.
    std::vector<InstallRecord> all() const;
    void save(const InstallRecord& record) const;
    // Drops one build's record; its manifests stay for another install of the same build.
    void forget(std::uint32_t app_id, std::string_view os) const;

    void save_manifest(const Manifest& manifest) const;
    std::optional<Manifest> load_manifest(std::uint32_t depot_id, std::uint64_t manifest_id) const;

  private:
    static std::optional<InstallRecord> read_record(const std::filesystem::path& path);
    std::filesystem::path app_dir(std::uint32_t app_id) const;
    std::filesystem::path record_path(std::uint32_t app_id, std::string_view os) const;
    void move_one_build_records() const;
    std::filesystem::path manifest_path(std::uint32_t depot_id, std::uint64_t manifest_id) const;

    std::filesystem::path dir_;
};

} // namespace fumarole::content
