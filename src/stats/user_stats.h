#pragma once

#include "cm/client.h"
#include "stats/stats_files.h"

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fumarole::stats {

// A stat's type in the app's stats schema.
enum class StatType : std::uint8_t {
    Int = 1,
    Float = 2,
    AvgRate = 3,
    Achievements = 4,
    GroupAchievements = 5,
};

struct Stat {
    std::uint32_t id = 0;
    std::string name;
    StatType type = StatType::Int;
    // Raw 32-bit value: an int32, a float's bits, or an achievement block's unlocked bits.
    std::uint32_t value = 0;
    std::optional<double> min;
    std::optional<double> max;
    bool increment_only = false;
    bool dirty = false;
};

struct Achievement {
    std::string name;
    std::uint32_t stat_id = 0;
    std::uint32_t bit = 0;
    std::string display_name;
    std::string description;
    bool hidden = false;
    bool achieved = false;
    std::uint32_t unlock_time = 0;
    bool stored = false;
};

struct StoreResult {
    int eresult = 0;
    std::size_t stats_sent = 0;
    std::size_t reverted = 0;
    // Achievements Steam now records as unlocked that were not before this store.
    std::vector<std::string> unlocked;
};

// The signed-in account's stats and achievements for one app: the schema and the user's values
// from Steam (ClientGetUserStats), changed locally and sent back with ClientStoreUserStats2. What
// Steam holds is kept in `files` after each.
// Safe to use from any thread.
class UserStats {
  public:
    UserStats(cm::Client& client, std::uint32_t app_id, std::uint64_t steam_id, StatsFiles files);

    // Fetches the schema and the account's values; returns Steam's EResult.
    int load();
    bool loaded();

    std::optional<std::int32_t> int_stat(std::string_view name);
    std::optional<float> float_stat(std::string_view name);
    // False for an unknown name, a type mismatch, or a value the schema's limits refuse.
    bool set_int_stat(std::string_view name, std::int32_t value);
    bool set_float_stat(std::string_view name, float value);

    // Names of the int, float and average-rate stats, in schema order.
    std::vector<std::string> stat_names();

    std::optional<Achievement> achievement(std::string_view name);
    bool set_achievement(std::string_view name, std::uint32_t now);
    std::size_t achievement_count();
    std::string achievement_name(std::size_t index);

    // Sends every changed stat to Steam; with nothing changed nothing is sent.
    StoreResult store();

  private:
    void keep_values() const;
    void parse_schema(const std::string& schema);
    Stat* find_stat(std::string_view name);
    Achievement* find_achievement(std::string_view name);
    Stat* stat_by_id(std::uint32_t id);

    cm::Client& client_;
    std::uint32_t app_id_;
    std::uint64_t steam_id_;
    StatsFiles files_;
    std::mutex mutex_;
    bool loaded_ = false;
    std::uint32_t crc_stats_ = 0;
    std::vector<Stat> stats_;
    std::vector<Achievement> achievements_;
};

} // namespace fumarole::stats
