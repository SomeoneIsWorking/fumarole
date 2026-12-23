#include "steamclient/client.h"
#include "steamclient/served.h"

#include <lucent/log.h>

// ISteamUserStats: the account's stats and achievements for the running app, read from and
// stored to Steam.
namespace fumarole::steamclient {

namespace {

stats::UserStats* loaded_stats(Interface* self) {
    stats::UserStats* stats = self->client->connection().user_stats();
    return stats != nullptr && stats->loaded() ? stats : nullptr;
}

bool FUMAROLE_THISCALL request_current_stats(Interface* self) {
    lucent::info("steamclient", "RequestCurrentStats -> true");
    Connection& connection = self->client->connection();
    connection.run_on_worker([&connection] {
        connection.request_user_stats();
    });
    return true;
}

bool FUMAROLE_THISCALL get_stat_float(Interface* self, const char* name, float* value) {
    stats::UserStats* stats = loaded_stats(self);
    std::optional<float> stat =
        stats != nullptr && name != nullptr ? stats->float_stat(name) : std::nullopt;
    if (stat && value != nullptr) {
        *value = *stat;
    }
    if (name != nullptr && self->client->first_call(std::string("GetStat ") + name)) {
        lucent::info("steamclient", "GetStat({}) -> {} (stats from Steam)", name,
                     stat ? std::to_string(*stat) : "unknown");
    }
    return stat.has_value();
}

bool FUMAROLE_THISCALL get_stat_int(Interface* self, const char* name, std::int32_t* value) {
    stats::UserStats* stats = loaded_stats(self);
    std::optional<std::int32_t> stat =
        stats != nullptr && name != nullptr ? stats->int_stat(name) : std::nullopt;
    if (stat && value != nullptr) {
        *value = *stat;
    }
    if (name != nullptr && self->client->first_call(std::string("GetStat ") + name)) {
        lucent::info("steamclient", "GetStat({}) -> {} (stats from Steam)", name,
                     stat ? std::to_string(*stat) : "unknown");
    }
    return stat.has_value();
}

bool FUMAROLE_THISCALL set_stat_float(Interface* self, const char* name, float value) {
    stats::UserStats* stats = loaded_stats(self);
    bool set = stats != nullptr && name != nullptr && stats->set_float_stat(name, value);
    lucent::info("steamclient", "SetStat({}, {}) -> {}, sent at StoreStats",
                 name != nullptr ? name : "", value, set);
    return set;
}

bool FUMAROLE_THISCALL set_stat_int(Interface* self, const char* name, std::int32_t value) {
    stats::UserStats* stats = loaded_stats(self);
    bool set = stats != nullptr && name != nullptr && stats->set_int_stat(name, value);
    lucent::info("steamclient", "SetStat({}, {}) -> {}, sent at StoreStats",
                 name != nullptr ? name : "", value, set);
    return set;
}

std::optional<stats::Achievement> achievement_of(Interface* self, const char* name) {
    stats::UserStats* stats = loaded_stats(self);
    std::optional<stats::Achievement> achievement =
        stats != nullptr && name != nullptr ? stats->achievement(name) : std::nullopt;
    if (name != nullptr && self->client->first_call(std::string("GetAchievement ") + name)) {
        lucent::info("steamclient", "GetAchievement({}) -> {} (stats from Steam)", name,
                     achievement ? (achievement->achieved ? "unlocked" : "locked") : "unknown");
    }
    return achievement;
}

bool FUMAROLE_THISCALL get_achievement(Interface* self, const char* name, bool* achieved) {
    std::optional<stats::Achievement> achievement = achievement_of(self, name);
    if (achievement && achieved != nullptr) {
        *achieved = achievement->achieved;
    }
    return achievement.has_value();
}

bool FUMAROLE_THISCALL get_achievement_and_unlock_time(Interface* self, const char* name,
                                                       bool* achieved, std::uint32_t* unlocked) {
    std::optional<stats::Achievement> achievement = achievement_of(self, name);
    if (achievement && achieved != nullptr) {
        *achieved = achievement->achieved;
    }
    if (achievement && unlocked != nullptr) {
        *unlocked = achievement->achieved ? achievement->unlock_time : 0;
    }
    return achievement.has_value();
}

bool FUMAROLE_THISCALL set_achievement(Interface* self, const char* name) {
    stats::UserStats* stats = loaded_stats(self);
    bool set = stats != nullptr && name != nullptr &&
               stats->set_achievement(name, self->client->connection().server_time());
    lucent::info("steamclient", "SetAchievement({}) -> {}, sent at StoreStats",
                 name != nullptr ? name : "", set);
    return set;
}

bool FUMAROLE_THISCALL store_stats(Interface* self) {
    Connection& connection = self->client->connection();
    if (connection.user_stats() == nullptr) {
        return false;
    }
    connection.run_on_worker([&connection] {
        connection.store_user_stats();
    });
    return true;
}

const char* FUMAROLE_THISCALL achievement_display_attribute(Interface* self, const char* name,
                                                            const char* key) {
    std::optional<stats::Achievement> achievement = achievement_of(self, name);
    if (!achievement || key == nullptr) {
        return "";
    }
    std::string_view attribute(key);
    if (attribute == "name") {
        return self->client->kept(achievement->display_name);
    }
    if (attribute == "desc") {
        return self->client->kept(achievement->description);
    }
    if (attribute == "hidden") {
        return achievement->hidden ? "1" : "0";
    }
    return "";
}

std::uint32_t FUMAROLE_THISCALL achievement_count(Interface* self) {
    stats::UserStats* stats = loaded_stats(self);
    return stats != nullptr ? static_cast<std::uint32_t>(stats->achievement_count()) : 0;
}

const char* FUMAROLE_THISCALL achievement_name(Interface* self, std::uint32_t index) {
    stats::UserStats* stats = loaded_stats(self);
    return stats != nullptr ? self->client->kept(stats->achievement_name(index)) : "";
}

} // namespace

std::vector<ServedMethod> user_stats_methods() {
    return {
        serve("RequestCurrentStats", &request_current_stats),
        serve("GetStatFloat", &get_stat_float),
        serve("GetStatInt32", &get_stat_int),
        // SDK 1.32's flat API numbers its overloads instead.
        serve("GetStat0", &get_stat_float),
        serve("GetStat", &get_stat_int),
        serve("SetStat0", &set_stat_float),
        serve("SetStat", &set_stat_int),
        serve("SetStatFloat", &set_stat_float),
        serve("SetStatInt32", &set_stat_int),
        serve("GetAchievement", &get_achievement),
        serve("GetAchievementAndUnlockTime", &get_achievement_and_unlock_time),
        serve("SetAchievement", &set_achievement),
        serve("StoreStats", &store_stats),
        serve("GetAchievementDisplayAttribute", &achievement_display_attribute),
        serve("GetNumAchievements", &achievement_count),
        serve("GetAchievementName", &achievement_name),
    };
}

} // namespace fumarole::steamclient
