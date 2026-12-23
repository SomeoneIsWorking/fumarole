#pragma once

#include "content/depots.h"
#include "content/manifest.h"
#include "fs/file_lock.h"
#include "kv/key_values.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fumarole::content {

struct InstalledDepot {
    std::uint32_t depot_id = 0;
    std::uint64_t manifest_id = 0;
    std::uint64_t size = 0;
    // The systems its app info names for it; empty when none.
    std::string oslist{};
    // The DLC it belongs to; 0 for the game's own.
    std::uint32_t dlc_app_id = 0;
};

// What Steam's manifest of an install needs beyond the build, kept so it can be written without
// asking Steam again. Records made before these were kept have no `install_dir`.
struct SteamFacts {
    // The app's folder name in every library (config/installdir).
    std::string install_dir;
    // The systems the app ships for.
    std::string oslist;
    // The compatibility tool Valve runs it with on Linux in place of a native build.
    std::string valve_tool;
    // The Steam id the install belongs to.
    std::uint64_t owner = 0;
    std::vector<SharedDepot> shared;

    bool known() const {
        return !install_dir.empty();
    }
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
    SteamFacts facts;
    // The "AppState" of the manifest Steam knows this install by, or did until fumarole took it
    // away for an update; empty for an install that is only fumarole's.
    kv::Node steam_state;
    // A move under way: where the copy is being made, or the old copy still to be removed.
    std::filesystem::path moving_to;
    std::filesystem::path moved_from;

    bool in_steam() const {
        return !steam_state.children.empty();
    }
};

// The build a command given no OS takes: the host's OS, else Windows, else the first.
std::optional<InstallRecord> preferred_build(std::vector<InstallRecord> builds);

// Install records, one per app and OS (`installed/<appid>/<os>.vdf`), and the clear-name manifests
// they point at (`manifests/<depot>_<manifest>.manifest`), under fumarole's data directory.
class InstallStore {
  public:
    // Moves records of the one-build layout (`installed/<appid>.vdf`) to their OS's name.
    explicit InstallStore(std::filesystem::path data_dir);

    // The app's recorded build for `os`.
    std::optional<InstallRecord> load(std::uint32_t app_id, std::string_view os) const;
    // Every recorded build of the app, by OS name.
    std::vector<InstallRecord> builds(std::uint32_t app_id) const;
    // Every recorded build of every app, by appid, then OS name.
    std::vector<InstallRecord> all() const;
    void save(const InstallRecord& record) const;
    // Drops one build's record; its manifests stay for another install of the same build.
    void forget(std::uint32_t app_id, std::string_view os) const;

    // Held while a command changes the app's files; throws when another process holds it.
    std::unique_ptr<fs::FileLock> lock(std::uint32_t app_id) const;

    void save_manifest(const Manifest& manifest) const;
    bool has_manifest(std::uint32_t depot_id, std::uint64_t manifest_id) const;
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
