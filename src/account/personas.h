#pragma once

#include "cm/client.h"

#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <span>
#include <string>

namespace fumarole::account {

// Other users' persona names, asked of Steam with ClientRequestFriendData and learnt from the
// ClientPersonaState messages it sends back. Safe to use from any thread.
class Personas {
  public:
    explicit Personas(cm::Client& client);

    std::optional<std::string> name(std::uint64_t steam_id);
    // Asks Steam for the names not known or already asked for; returns how many were asked.
    std::size_t request(std::span<const std::uint64_t> steam_ids);
    // Called on the CM reader thread with each user whose name arrived.
    void on_name(std::function<void(std::uint64_t)> handler);

  private:
    cm::Client& client_;
    std::mutex mutex_;
    std::map<std::uint64_t, std::string> names_;
    std::set<std::uint64_t> asked_;
    std::function<void(std::uint64_t)> on_name_;
};

} // namespace fumarole::account
