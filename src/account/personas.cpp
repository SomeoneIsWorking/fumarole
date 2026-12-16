#include "account/personas.h"

#include "cm/emsg.h"

#include <steammessages_clientserver_friends.pb.h>

namespace fumarole::account {

namespace {

// k_EClientPersonaStateFlagPlayerName.
constexpr std::uint32_t kPlayerNameFlag = 2;

} // namespace

Personas::Personas(cm::Client& client) : client_(client) {
    client_.on(cm::EMsg::ClientPersonaState, [this](const cm::Packet& packet) {
        auto message = packet.parse<CMsgClientPersonaState>();
        for (const auto& user : message.friends()) {
            if (!user.has_player_name()) {
                continue;
            }
            std::function<void(std::uint64_t)> handler;
            {
                std::lock_guard lock(mutex_);
                names_[user.friendid()] = user.player_name();
                handler = on_name_;
            }
            if (handler) {
                handler(user.friendid());
            }
        }
    });
}

std::optional<std::string> Personas::name(std::uint64_t steam_id) {
    std::lock_guard lock(mutex_);
    auto found = names_.find(steam_id);
    if (found == names_.end()) {
        return std::nullopt;
    }
    return found->second;
}

std::size_t Personas::request(std::span<const std::uint64_t> steam_ids) {
    CMsgClientRequestFriendData request;
    request.set_persona_state_requested(kPlayerNameFlag);
    {
        std::lock_guard lock(mutex_);
        for (std::uint64_t steam_id : steam_ids) {
            if (!names_.contains(steam_id) && asked_.insert(steam_id).second) {
                request.add_friends(steam_id);
            }
        }
    }
    if (request.friends_size() > 0) {
        client_.send(cm::EMsg::ClientRequestFriendData, request);
    }
    return static_cast<std::size_t>(request.friends_size());
}

void Personas::on_name(std::function<void(std::uint64_t)> handler) {
    std::lock_guard lock(mutex_);
    on_name_ = std::move(handler);
}

} // namespace fumarole::account
