#pragma once

#include "account/personas.h"
#include "cm/client.h"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <vector>

namespace fumarole::account {

// EFriendRelationship.
enum class Relationship : std::uint8_t {
    None = 0,
    Blocked = 1,
    RequestRecipient = 2,
    Friend = 3,
    RequestInitiator = 4,
    Ignored = 5,
    IgnoredFriend = 6,
};

struct FriendEntry {
    std::uint64_t steam_id = 0;
    Relationship relationship = Relationship::None;
};

// The account's friends list (users only, not groups) from the ClientFriendsList messages Steam
// sends after logon and on every change, with each new user's persona asked of Steam. Safe to use
// from any thread.
class Friends {
  public:
    Friends(cm::Client& client, Personas& personas);

    // Waits up to `timeout` for Steam's first full list; true once it arrived.
    bool wait_loaded(std::chrono::milliseconds timeout);
    // The users with a relationship, in the order Steam listed them.
    std::vector<FriendEntry> list();
    Relationship relationship(std::uint64_t steam_id);
    // Called on the CM reader thread with each user whose relationship changed after the first
    // list.
    void on_change(std::function<void(std::uint64_t)> handler);

  private:
    Personas& personas_;
    std::mutex mutex_;
    std::condition_variable loaded_changed_;
    bool loaded_ = false;
    std::vector<FriendEntry> entries_;
    std::function<void(std::uint64_t)> on_change_;
};

} // namespace fumarole::account
