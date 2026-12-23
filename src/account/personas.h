#pragma once

#include "cm/client.h"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <span>
#include <string>

namespace fumarole::account {

// What Steam last said of a user.
struct Persona {
    std::optional<std::string> name;
    // EPersonaState: 0 offline, 1 online, 2 busy, 3 away, 4 snooze, 5 looking to trade, 6 to play.
    std::uint32_t state = 0;
    // The game being played (a CGameID; an app's id is the app id), 0 when none.
    std::uint64_t game_id = 0;
    std::uint32_t game_server_ip = 0;
    std::uint16_t game_server_port = 0;
    std::uint16_t query_port = 0;
    std::uint64_t lobby = 0;
    // The name Steam sends with the game, often empty for one it sells.
    std::string game_name;
    // What the game says the user does (rich presence), by its keys.
    std::map<std::string, std::string> rich_presence;
    // The picture's SHA-1 as lower-case hex; empty when there is none.
    std::string avatar;
    // Unix seconds the user was last online, 0 when Steam does not say.
    std::uint32_t last_seen = 0;
};

// EPersonaChange flags of what a ClientPersonaState entry changed.
inline constexpr std::uint32_t kPersonaChangeName = 0x1U;
inline constexpr std::uint32_t kPersonaChangeStatus = 0x2U;
inline constexpr std::uint32_t kPersonaChangeComeOnline = 0x4U;
inline constexpr std::uint32_t kPersonaChangeGoneOffline = 0x8U;
inline constexpr std::uint32_t kPersonaChangeGamePlayed = 0x10U;
inline constexpr std::uint32_t kPersonaChangeAvatar = 0x40U;
inline constexpr std::uint32_t kPersonaChangeRelationshipChanged = 0x200U;
inline constexpr std::uint32_t kPersonaChangeRichPresence = 0x4000U;

// Other users' personas, asked of Steam with ClientRequestFriendData and learnt from the
// ClientPersonaState messages it sends back, for friends without asking. Safe to use from any
// thread.
class Personas {
  public:
    explicit Personas(cm::Client& client);

    std::optional<std::string> name(std::uint64_t steam_id);
    std::optional<Persona> persona(std::uint64_t steam_id);
    // Asks Steam for the personas not known or already asked for; returns how many were asked.
    std::size_t request(std::span<const std::uint64_t> steam_ids);
    // Asks for these users again, known or not.
    void refresh(std::span<const std::uint64_t> steam_ids);
    // Waits up to `timeout` until every one of these users has a name; false when some have none.
    bool wait_named(std::span<const std::uint64_t> steam_ids, std::chrono::milliseconds timeout);
    // Called on the CM reader thread with each user whose persona changed and the EPersonaChange
    // flags of what changed.
    void on_change(std::function<void(std::uint64_t, std::uint32_t)> handler);

  private:
    cm::Client& client_;
    std::mutex mutex_;
    std::condition_variable learnt_;
    std::map<std::uint64_t, Persona> personas_;
    std::set<std::uint64_t> asked_;
    std::function<void(std::uint64_t, std::uint32_t)> on_change_;
};

} // namespace fumarole::account
