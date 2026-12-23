#pragma once

#include "account/session.h"
#include "cm/client.h"

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace fumarole::account {

// One line of a conversation with a friend.
struct ChatMessage {
    std::uint64_t friend_id = 0;
    // Sent by this account, here or on another of its devices.
    bool mine = false;
    // Steam's clock, Unix seconds, and the order of messages within a second.
    std::uint32_t time = 0;
    std::uint32_t ordinal = 0;
    std::string text;
};

// Conversations with friends, through Steam's FriendMessages service: the recent messages it
// keeps, sending, and what comes in. Safe to use from any thread.
class Messages {
  public:
    explicit Messages(cm::Client& client);

    // The recent messages with a friend, oldest first.
    std::vector<ChatMessage> recent(const Session& session, std::uint64_t friend_id);
    // The message as Steam took it; throws when it refused.
    ChatMessage send(std::uint64_t friend_id, const std::string& text);
    // Called on the CM reader thread with each message that comes in.
    void on_message(std::function<void(const ChatMessage&)> handler);

  private:
    cm::Client& client_;
    std::mutex mutex_;
    std::function<void(const ChatMessage&)> on_message_;
};

} // namespace fumarole::account
