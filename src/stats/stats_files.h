#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace fumarole::stats {

// An achievement stat as it is kept: its unlocked bits and when each was unlocked.
struct KeptUnlock {
    std::uint32_t bit = 0;
    std::uint32_t time = 0;
};
struct KeptStat {
    std::uint32_t id = 0;
    std::uint32_t value = 0;
    std::vector<KeptUnlock> unlocks;
};

// An app's stats on disk, `<data>/stats`, named and laid out as the Steam client keeps them in its
// `appcache/stats`: the schema as Steam sent it, and the account's values. Launchers read a game's
// achievements from them. A file that cannot be written is logged; the game goes on without it.
class StatsFiles {
  public:
    StatsFiles(const std::filesystem::path& data_dir, std::uint32_t app_id, std::uint64_t steam_id);

    void keep_schema(std::string_view schema) const;
    void keep_values(const std::vector<KeptStat>& stats) const;

  private:
    std::filesystem::path schema_;
    std::filesystem::path values_;
};

} // namespace fumarole::stats
