#include "account/messages.h"

#include "cm/emsg.h"

#include <steammessages_friendmessages.steamclient.pb.h>

#include <algorithm>
#include <chrono>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace fumarole::account {

namespace {

constexpr auto kTimeout = std::chrono::seconds(20);
constexpr std::uint32_t kRecentCount = 50;
// EChatEntryType: a line of text.
constexpr std::int32_t kChatText = 1;
// The Steam id of a person's account in the public universe, less its account number.
constexpr std::uint64_t kPersonBase = 76561197960265728ULL;

} // namespace

Messages::Messages(cm::Client& client) : client_(client) {
    client_.on(cm::EMsg::ServiceMethod, [this](const cm::Packet& packet) {
        if (packet.header.target_job_name() == "FriendMessagesClient.NotifyAckMessageEcho#1") {
            const auto read = packet.parse<CFriendMessages_AckMessage_Notification>();
            std::function<void(std::uint64_t)> handler;
            {
                std::lock_guard lock(mutex_);
                handler = on_read_;
            }
            if (handler) {
                handler(read.steamid_partner());
            }
            return;
        }
        if (packet.header.target_job_name() != "FriendMessagesClient.IncomingMessage#1") {
            return;
        }
        const auto message = packet.parse<CFriendMessages_IncomingMessage_Notification>();
        if (message.chat_entry_type() != kChatText) {
            return;
        }
        std::function<void(const ChatMessage&)> handler;
        {
            std::lock_guard lock(mutex_);
            handler = on_message_;
        }
        if (handler) {
            handler({message.steamid_friend(), message.local_echo(),
                     message.rtime32_server_timestamp(), message.ordinal(),
                     message.message_no_bbcode().empty() ? message.message()
                                                         : message.message_no_bbcode()});
        }
    });
}

std::vector<ChatMessage> Messages::recent(const Session& session, std::uint64_t friend_id) {
    CFriendMessages_GetRecentMessages_Request request;
    request.set_steamid1(session.steam_id());
    request.set_steamid2(friend_id);
    request.set_count(kRecentCount);
    request.set_bbcode_format(false);
    const cm::Packet packet =
        client_.call_service("FriendMessages.GetRecentMessages#1", request, true, kTimeout);
    if (packet.eresult() != cm::kResultOk) {
        throw std::runtime_error("Steam gave no messages (EResult " +
                                 std::to_string(packet.eresult()) + ")");
    }
    const auto me = static_cast<std::uint32_t>(session.steam_id());
    std::vector<ChatMessage> out;
    const auto response = packet.parse<CFriendMessages_GetRecentMessages_Response>();
    for (const auto& message : response.messages()) {
        out.push_back({friend_id, message.accountid() == me, message.timestamp(), message.ordinal(),
                       message.message()});
    }
    std::ranges::sort(out, {}, [](const ChatMessage& message) {
        return std::tuple(message.time, message.ordinal);
    });
    return out;
}

ChatMessage Messages::send(std::uint64_t friend_id, const std::string& text) {
    CFriendMessages_SendMessage_Request request;
    request.set_steamid(friend_id);
    request.set_chat_entry_type(kChatText);
    request.set_message(text);
    request.set_contains_bbcode(false);
    const cm::Packet packet =
        client_.call_service("FriendMessages.SendMessage#1", request, true, kTimeout);
    if (packet.eresult() != cm::kResultOk) {
        throw std::runtime_error("Steam did not take the message (EResult " +
                                 std::to_string(packet.eresult()) + ")");
    }
    const auto response = packet.parse<CFriendMessages_SendMessage_Response>();
    return {friend_id, true, response.server_timestamp(), response.ordinal(),
            response.message_without_bb_code().empty() ? text : response.message_without_bb_code()};
}

std::vector<Unread> Messages::unread() {
    CFriendsMessages_GetActiveMessageSessions_Request request;
    request.set_only_sessions_with_messages(true);
    const cm::Packet packet =
        client_.call_service("FriendMessages.GetActiveMessageSessions#1", request, true, kTimeout);
    if (packet.eresult() != cm::kResultOk) {
        throw std::runtime_error("Steam did not say what is unread (EResult " +
                                 std::to_string(packet.eresult()) + ")");
    }
    std::vector<Unread> out;
    const auto response = packet.parse<CFriendsMessages_GetActiveMessageSessions_Response>();
    for (const auto& with : response.message_sessions()) {
        if (with.unread_message_count() != 0) {
            out.push_back({kPersonBase + with.accountid_friend(), with.unread_message_count()});
        }
    }
    return out;
}

void Messages::mark_read(std::uint64_t friend_id, std::uint32_t time) {
    CFriendMessages_AckMessage_Notification read;
    read.set_steamid_partner(friend_id);
    read.set_timestamp(time);
    client_.notify_service("FriendMessages.AckMessage#1", read);
}

void Messages::on_read(std::function<void(std::uint64_t)> handler) {
    std::lock_guard lock(mutex_);
    on_read_ = std::move(handler);
}

void Messages::on_message(std::function<void(const ChatMessage&)> handler) {
    std::lock_guard lock(mutex_);
    on_message_ = std::move(handler);
}

} // namespace fumarole::account
