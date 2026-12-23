#include "account/personas.h"

#include "cm/emsg.h"
#include "crypto/hex.h"

#include <steammessages_clientserver_friends.pb.h>

#include <algorithm>
#include <utility>

namespace fumarole::account {

namespace {

// EClientPersonaStateFlag.
constexpr std::uint32_t kRichPresenceFlag = 0x1000U;
// Status | PlayerName | QueryPort | Presence | LastSeen | GameExtraInfo | RichPresence.
constexpr std::uint32_t kRequestedFlags =
    0x1U | 0x2U | 0x4U | 0x10U | 0x40U | 0x100U | kRichPresenceFlag;
constexpr std::uint32_t kOffline = 0;

std::string avatar_of(const std::string& hash) {
    const bool set = std::ranges::any_of(hash, [](char byte) {
        return byte != 0;
    });
    return set ? crypto::to_hex(hash) : std::string();
}

// Applies one ClientPersonaState entry, sent with `flags`; returns the EPersonaChange flags of
// what changed.
std::uint32_t apply(Persona& persona, const CMsgClientPersonaState::Friend& user,
                    std::uint32_t flags) {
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
        if (persona.state == kOffline && persona.game_id != 0) {
            persona.game_id = 0;
            persona.lobby = 0;
            persona.rich_presence.clear();
            changed |= kPersonaChangeGamePlayed;
        }
    }
    if (user.has_gameid() || user.has_game_played_app_id()) {
        const std::uint64_t game_id =
            user.gameid() != 0 ? user.gameid() : user.game_played_app_id();
        if (persona.game_id != game_id) {
            persona.game_id = game_id;
            persona.rich_presence.clear();
            changed |= kPersonaChangeGamePlayed;
        }
        persona.game_server_ip = user.game_server_ip();
        persona.game_server_port = static_cast<std::uint16_t>(user.game_server_port());
        persona.query_port = static_cast<std::uint16_t>(user.query_port());
        persona.lobby = user.game_lobby_id();
        persona.game_name = user.game_name();
    }
    if ((flags & kRichPresenceFlag) != 0 || user.rich_presence_size() > 0) {
        std::map<std::string, std::string> presence;
        for (const auto& entry : user.rich_presence()) {
            presence[entry.key()] = entry.value();
        }
        if (persona.rich_presence != presence) {
            persona.rich_presence = std::move(presence);
            changed |= kPersonaChangeRichPresence;
        }
    }
    if (user.has_avatar_hash()) {
        std::string avatar = avatar_of(user.avatar_hash());
        if (persona.avatar != avatar) {
            persona.avatar = std::move(avatar);
            changed |= kPersonaChangeAvatar;
        }
    }
    if (user.has_last_seen_online() || user.has_last_logoff()) {
        persona.last_seen = std::max(user.last_seen_online(), user.last_logoff());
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
                changed = apply(personas_[user.friendid()], user, message.status_flags());
                handler = on_change_;
            }
            learnt_.notify_all();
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

void Personas::refresh(std::span<const std::uint64_t> steam_ids) {
    if (steam_ids.empty()) {
        return;
    }
    CMsgClientRequestFriendData request;
    request.set_persona_state_requested(kRequestedFlags);
    request.mutable_friends()->Assign(steam_ids.begin(), steam_ids.end());
    {
        std::lock_guard lock(mutex_);
        asked_.insert(steam_ids.begin(), steam_ids.end());
    }
    client_.send(cm::EMsg::ClientRequestFriendData, request);
}

bool Personas::wait_named(std::span<const std::uint64_t> steam_ids,
                          std::chrono::milliseconds timeout) {
    std::unique_lock lock(mutex_);
    return learnt_.wait_for(lock, timeout, [this, steam_ids] {
        return std::ranges::all_of(steam_ids, [this](std::uint64_t steam_id) {
            const auto known = personas_.find(steam_id);
            return known != personas_.end() && known->second.name.has_value();
        });
    });
}

void Personas::on_change(std::function<void(std::uint64_t, std::uint32_t)> handler) {
    std::lock_guard lock(mutex_);
    on_change_ = std::move(handler);
}

} // namespace fumarole::account
