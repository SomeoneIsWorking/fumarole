#include "stats/user_stats.h"

#include "kv/key_values.h"

#include <steammessages_clientserver_userstats.pb.h>

#include <lucent/log.h>

#include <bit>
#include <charconv>
#include <cstring>
#include <locale>
#include <span>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>

namespace fumarole::stats {

namespace {

constexpr auto kStatsTimeout = std::chrono::seconds(30);
constexpr std::uint32_t kBitsPerBlock = 32;

template <class Number> std::optional<Number> number_of(std::string_view text) {
    if (text.empty()) {
        return std::nullopt;
    }
    Number value{};
    if constexpr (std::is_floating_point_v<Number>) {
        // Apple's libc++ only has floating-point from_chars from macOS 26, so
        // floats go through a stream in the classic locale.
        std::istringstream stream{std::string(text)};
        stream.imbue(std::locale::classic());
        stream >> value;
        if (stream.fail()) {
            return std::nullopt;
        }
    } else {
        auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
        if (ec != std::errc()) {
            return std::nullopt;
        }
    }
    return value;
}

// Schemas spell a type as a number or, in older ones, as a name.
StatType type_of(std::string_view text) {
    if (std::optional<int> number = number_of<int>(text)) {
        return static_cast<StatType>(*number);
    }
    if (text == "FLOAT") {
        return StatType::Float;
    }
    if (text == "AVGRATE") {
        return StatType::AvgRate;
    }
    if (text == "ACHIEVEMENTS") {
        return StatType::Achievements;
    }
    if (text == "GROUPACHIEVEMENTS") {
        return StatType::GroupAchievements;
    }
    return StatType::Int;
}

// A display string: a plain value, or a block of languages of which English is taken.
std::string display_text(const kv::Node* node) {
    if (node == nullptr) {
        return {};
    }
    if (node->children.empty()) {
        return node->value;
    }
    return std::string(node->text("english"));
}

bool is_number(StatType type) {
    return type == StatType::Int || type == StatType::Float || type == StatType::AvgRate;
}

bool within_limits(const Stat& stat, double value, double current) {
    if (stat.min && value < *stat.min) {
        return false;
    }
    if (stat.max && value > *stat.max) {
        return false;
    }
    return !stat.increment_only || value >= current;
}

} // namespace

UserStats::UserStats(cm::Client& client, std::uint32_t app_id, std::uint64_t steam_id,
                     StatsFiles files)
    : client_(client), app_id_(app_id), steam_id_(steam_id), files_(std::move(files)) {
}

int UserStats::load() {
    CMsgClientGetUserStats request;
    request.set_game_id(app_id_);
    request.set_steam_id_for_user(steam_id_);
    request.set_schema_local_version(-1);
    request.set_crc_stats(0);
    auto response = client_.call(cm::EMsg::ClientGetUserStats, request, kStatsTimeout)
                        .parse<CMsgClientGetUserStatsResponse>();
    if (response.eresult() != cm::kResultOk) {
        return response.eresult();
    }
    std::lock_guard lock(mutex_);
    stats_.clear();
    achievements_.clear();
    parse_schema(response.schema());
    crc_stats_ = response.crc_stats();
    for (const auto& value : response.stats()) {
        if (Stat* stat = stat_by_id(value.stat_id())) {
            stat->value = value.stat_value();
        }
    }
    for (Achievement& achievement : achievements_) {
        Stat* block = stat_by_id(achievement.stat_id);
        achievement.achieved = block != nullptr && ((block->value >> achievement.bit) & 1U) != 0;
        achievement.stored = achievement.achieved;
    }
    for (const auto& block : response.achievement_blocks()) {
        for (Achievement& achievement : achievements_) {
            if (achievement.stat_id == block.achievement_id() &&
                std::cmp_less(achievement.bit, block.unlock_time_size())) {
                achievement.unlock_time = block.unlock_time(static_cast<int>(achievement.bit));
            }
        }
    }
    loaded_ = true;
    if (!response.schema().empty()) {
        files_.keep_schema(response.schema());
        keep_values();
    }
    std::size_t unlocked = 0;
    for (const Achievement& achievement : achievements_) {
        unlocked += achievement.achieved ? 1 : 0;
    }
    lucent::info("stats", "app {}: schema of {} stats and {} achievements, {} unlocked", app_id_,
                 stats_.size(), achievements_.size(), unlocked);
    return response.eresult();
}

void UserStats::keep_values() const {
    std::vector<KeptStat> kept;
    kept.reserve(stats_.size());
    for (const Stat& stat : stats_) {
        KeptStat& entry = kept.emplace_back();
        entry.id = stat.id;
        entry.value = stat.value;
        for (const Achievement& achievement : achievements_) {
            if (achievement.stat_id == stat.id && achievement.stored) {
                entry.unlocks.push_back({achievement.bit, achievement.unlock_time});
            }
        }
    }
    files_.keep_values(kept);
}

void UserStats::parse_schema(const std::string& schema) {
    if (schema.empty()) {
        return;
    }
    kv::Node root = kv::parse_binary(
        std::span(reinterpret_cast<const std::byte*>(schema.data()), schema.size()));
    if (root.children.empty()) {
        return;
    }
    const kv::Node* stats = root.children.front().find("stats");
    if (stats == nullptr) {
        return;
    }
    for (const kv::Node& entry : stats->children) {
        std::optional<std::uint32_t> id = number_of<std::uint32_t>(entry.key);
        if (!id) {
            continue;
        }
        Stat stat;
        stat.id = *id;
        stat.type = type_of(entry.text("type"));
        stat.name = std::string(entry.text("name"));
        stat.min = number_of<double>(entry.text("min"));
        stat.max = number_of<double>(entry.text("max"));
        stat.increment_only = entry.text("incrementonly") == "1";
        if (std::string_view initial = entry.text("default"); !initial.empty()) {
            if (stat.type == StatType::Int) {
                stat.value =
                    static_cast<std::uint32_t>(number_of<std::int32_t>(initial).value_or(0));
            } else if (is_number(stat.type)) {
                stat.value = std::bit_cast<std::uint32_t>(number_of<float>(initial).value_or(0.0F));
            }
        }
        if (const kv::Node* bits = entry.find("bits")) {
            for (const kv::Node& bit : bits->children) {
                std::optional<std::uint32_t> index = number_of<std::uint32_t>(bit.key);
                if (!index || *index >= kBitsPerBlock) {
                    continue;
                }
                Achievement achievement;
                achievement.name = std::string(bit.text("name"));
                achievement.stat_id = stat.id;
                achievement.bit = *index;
                const kv::Node* display = bit.find("display");
                if (display != nullptr) {
                    achievement.display_name = display_text(display->find("name"));
                    achievement.description = display_text(display->find("desc"));
                    achievement.hidden = display->text("hidden") == "1";
                }
                achievements_.push_back(std::move(achievement));
            }
        }
        stats_.push_back(std::move(stat));
    }
}

bool UserStats::loaded() {
    std::lock_guard lock(mutex_);
    return loaded_;
}

Stat* UserStats::find_stat(std::string_view name) {
    for (Stat& stat : stats_) {
        if (is_number(stat.type) && stat.name == name) {
            return &stat;
        }
    }
    return nullptr;
}

Achievement* UserStats::find_achievement(std::string_view name) {
    for (Achievement& achievement : achievements_) {
        if (achievement.name == name) {
            return &achievement;
        }
    }
    return nullptr;
}

Stat* UserStats::stat_by_id(std::uint32_t id) {
    for (Stat& stat : stats_) {
        if (stat.id == id) {
            return &stat;
        }
    }
    return nullptr;
}

std::optional<std::int32_t> UserStats::int_stat(std::string_view name) {
    std::lock_guard lock(mutex_);
    Stat* stat = find_stat(name);
    if (stat == nullptr || stat->type != StatType::Int) {
        return std::nullopt;
    }
    return static_cast<std::int32_t>(stat->value);
}

std::optional<float> UserStats::float_stat(std::string_view name) {
    std::lock_guard lock(mutex_);
    Stat* stat = find_stat(name);
    if (stat == nullptr || stat->type == StatType::Int) {
        return std::nullopt;
    }
    return std::bit_cast<float>(stat->value);
}

bool UserStats::set_int_stat(std::string_view name, std::int32_t value) {
    std::lock_guard lock(mutex_);
    Stat* stat = find_stat(name);
    if (stat == nullptr || stat->type != StatType::Int ||
        !within_limits(*stat, value, static_cast<std::int32_t>(stat->value))) {
        return false;
    }
    if (static_cast<std::int32_t>(stat->value) != value) {
        stat->value = static_cast<std::uint32_t>(value);
        stat->dirty = true;
    }
    return true;
}

bool UserStats::set_float_stat(std::string_view name, float value) {
    std::lock_guard lock(mutex_);
    Stat* stat = find_stat(name);
    if (stat == nullptr || stat->type != StatType::Float ||
        !within_limits(*stat, value, std::bit_cast<float>(stat->value))) {
        return false;
    }
    if (std::bit_cast<float>(stat->value) != value) {
        stat->value = std::bit_cast<std::uint32_t>(value);
        stat->dirty = true;
    }
    return true;
}

std::vector<std::string> UserStats::stat_names() {
    std::lock_guard lock(mutex_);
    std::vector<std::string> names;
    for (const Stat& stat : stats_) {
        if (is_number(stat.type)) {
            names.push_back(stat.name);
        }
    }
    return names;
}

std::optional<Achievement> UserStats::achievement(std::string_view name) {
    std::lock_guard lock(mutex_);
    Achievement* achievement = find_achievement(name);
    if (achievement == nullptr) {
        return std::nullopt;
    }
    return *achievement;
}

bool UserStats::set_achievement(std::string_view name, std::uint32_t now) {
    std::lock_guard lock(mutex_);
    Achievement* achievement = find_achievement(name);
    Stat* block = achievement != nullptr ? stat_by_id(achievement->stat_id) : nullptr;
    if (block == nullptr) {
        return false;
    }
    if (!achievement->achieved) {
        achievement->achieved = true;
        achievement->unlock_time = now;
        block->value |= 1U << achievement->bit;
        block->dirty = true;
    }
    return true;
}

std::size_t UserStats::achievement_count() {
    std::lock_guard lock(mutex_);
    return achievements_.size();
}

std::string UserStats::achievement_name(std::size_t index) {
    std::lock_guard lock(mutex_);
    return index < achievements_.size() ? achievements_[index].name : std::string();
}

StoreResult UserStats::store() {
    StoreResult result;
    CMsgClientStoreUserStats2 request;
    {
        std::lock_guard lock(mutex_);
        request.set_game_id(app_id_);
        request.set_settor_steam_id(steam_id_);
        request.set_settee_steam_id(steam_id_);
        request.set_crc_stats(crc_stats_);
        request.set_explicit_reset(false);
        for (const Stat& stat : stats_) {
            if (stat.dirty) {
                auto* entry = request.add_stats();
                entry->set_stat_id(stat.id);
                entry->set_stat_value(stat.value);
            }
        }
    }
    result.stats_sent = static_cast<std::size_t>(request.stats_size());
    if (result.stats_sent == 0) {
        result.eresult = cm::kResultOk;
        return result;
    }
    auto response = client_.call(cm::EMsg::ClientStoreUserStats2, request, kStatsTimeout)
                        .parse<CMsgClientStoreUserStatsResponse>();
    result.eresult = response.eresult();
    std::lock_guard lock(mutex_);
    if (result.eresult != cm::kResultOk) {
        return result;
    }
    crc_stats_ = response.crc_stats();
    for (Stat& stat : stats_) {
        stat.dirty = false;
    }
    for (const auto& failed : response.stats_failed_validation()) {
        if (Stat* stat = stat_by_id(failed.stat_id())) {
            stat->value = failed.reverted_stat_value();
            ++result.reverted;
        }
    }
    for (Achievement& achievement : achievements_) {
        Stat* block = stat_by_id(achievement.stat_id);
        achievement.achieved = block != nullptr && ((block->value >> achievement.bit) & 1U) != 0;
        if (achievement.achieved && !achievement.stored) {
            achievement.stored = true;
            result.unlocked.push_back(achievement.name);
        }
    }
    keep_values();
    return result;
}

} // namespace fumarole::stats
