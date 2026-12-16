#include "account/personas.h"

#include "cm/emsg.h"

#include <steammessages_clientserver_friends.pb.h>

#include <utility>

namespace fumarole::account {

namespace {

// EClientPersonaStateFlag Status | PlayerName | QueryPort | Presence | GameExtraInfo.
constexpr std::uint32_t kRequestedFlags = 0x1U | 0x2U | 0x4U | 0x10U | 0x100U;
constexpr std::uint32_t kOffline = 0;

// Applies one ClientPersonaState entry; returns the EPersonaChange flags of what changed.
std::uint32_t apply(Persona& persona, const CMsgClientPersonaState::Friend& user) {
    std::uint32_t changed = 0;
    if (user.has_player_name() && persona.name != user.player_name()) {
        persona.name = user.player_name();
        changed |= kPersonaChangeName;
    }
    if (user.has_persona_state() && persona.state != user.persona_state()) {
        if (persona.state == kOffline) {
            changed |= kPersonaChangeComeOnline;
        } else if (user.persona_state() == kOffline) {
            changed |= kPersonaChangeGoneOffline;
        }
        persona.state = user.persona_state();
        changed |= kPersonaChangeStatus;
    }
    if (user.has_gameid() || user.has_game_played_app_id()) {
        const std::uint64_t game_id =
            user.gameid() != 0 ? user.gameid() : user.game_played_app_id();
        if (persona.game_id != game_id) {
            persona.game_id = game_id;
            changed |= kPersonaChangeGamePlayed;
        }
        persona.game_server_ip = user.game_server_ip();
        persona.game_server_port = static_cast<std::uint16_t>(user.game_server_port());
        persona.query_port = static_cast<std::uint16_t>(user.query_port());
        persona.lobby = user.game_lobby_id();
    }
    return changed;
}

} // namespace

Personas::Personas(cm::Client& client) : client_(client) {
    client_.on(cm::EMsg::ClientPersonaState, [this](const cm::Packet& packet) {
        auto message = packet.parse<CMsgClientPersonaState>();
        for (const auto& user : message.friends()) {
            std::uint32_t changed = 0;
            std::function<void(std::uint64_t, std::uint32_t)> handler;
            {
                std::lock_guard lock(mutex_);
                changed = apply(personas_[user.friendid()], user);
                handler = on_change_;
            }
            if (changed != 0 && handler) {
                handler(user.friendid(), changed);
            }
        }
    });
}

std::optional<std::string> Personas::name(std::uint64_t steam_id) {
    std::lock_guard lock(mutex_);
    auto found = personas_.find(steam_id);
    if (found == personas_.end()) {
        return std::nullopt;
    }
    return found->second.name;
}

std::optional<Persona> Personas::persona(std::uint64_t steam_id) {
    std::lock_guard lock(mutex_);
    auto found = personas_.find(steam_id);
    if (found == personas_.end()) {
        return std::nullopt;
    }
    return found->second;
}

std::size_t Personas::request(std::span<const std::uint64_t> steam_ids) {
    CMsgClientRequestFriendData request;
    request.set_persona_state_requested(kRequestedFlags);
    {
        std::lock_guard lock(mutex_);
        for (std::uint64_t steam_id : steam_ids) {
            auto known = personas_.find(steam_id);
            const bool named = known != personas_.end() && known->second.name.has_value();
            if (!named && asked_.insert(steam_id).second) {
                request.add_friends(steam_id);
            }
        }
    }
    if (request.friends_size() > 0) {
        client_.send(cm::EMsg::ClientRequestFriendData, request);
    }
    return static_cast<std::size_t>(request.friends_size());
}

void Personas::on_change(std::function<void(std::uint64_t, std::uint32_t)> handler) {
    std::lock_guard lock(mutex_);
    on_change_ = std::move(handler);
}

} // namespace fumarole::account
