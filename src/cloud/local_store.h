#pragma once

#include <cstdint>
#include <filesystem>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fumarole::cloud {

struct StoredFile {
    std::string name;
    std::uint64_t size = 0;
};

// The ISteamRemoteStorage files of one app: its local cloud store (`AppUserData::remote_dir`),
// which `fumarole launch` brings up to the cloud before the game starts. Files carry
// `/`-separated relative names; Auto-Cloud files (under a `%Prefix%` directory) are not part of
// it. Writes stay local. Safe to use from any thread.
class LocalStore {
  public:
    explicit LocalStore(std::filesystem::path remote_dir);

    bool write(std::string_view name, std::string_view bytes);
    std::optional<std::string> read(std::string_view name);
    bool exists(std::string_view name);
    std::optional<std::uint64_t> size(std::string_view name);
    // Unix seconds of the last write; 0 for a missing file.
    std::int64_t timestamp(std::string_view name);
    bool remove(std::string_view name);
    // Forgetting keeps the local file but takes it out of the cloud's keeping.
    bool forget(std::string_view name);
    bool persisted(std::string_view name);
    std::vector<StoredFile> files();
    std::uint64_t used_bytes();
    // Files written or deleted by the game since the store was opened.
    std::set<std::string> changed();

  private:
    std::optional<std::filesystem::path> path_of(std::string_view name) const;

    std::filesystem::path dir_;
    std::mutex mutex_;
    std::set<std::string, std::less<>> forgotten_;
    std::set<std::string> changed_;
};

} // namespace fumarole::cloud
