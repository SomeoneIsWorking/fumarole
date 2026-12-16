#include "steamclient/client.h"
#include "steamclient/served.h"

#include <lucent/log.h>

#include <array>

// ISteamFriends: the signed-in account's persona, its friends list and the friends' personas,
// and other users' names, from Steam.
namespace fumarole::steamclient {

namespace {

using account::Relationship;

// What Steam answers for a user whose name it has not sent yet.
constexpr const char* kUnknownName = "[unknown]";

// EFriendFlags and the relationship each selects.
struct FlagRelationship {
    std::uint32_t flag;
    Relationship relationship;
};
constexpr std::array kFlagRelationships{
    FlagRelationship{0x1U, Relationship::Blocked},
    FlagRelationship{0x2U, Relationship::RequestRecipient},
    FlagRelationship{0x4U, Relationship::Friend},
    FlagRelationship{0x80U, Relationship::RequestInitiator},
    FlagRelationship{0x200U, Relationship::Ignored},
    FlagRelationship{0x400U, Relationship::IgnoredFriend},
};

bool selected(Relationship relationship, int flags) {
    for (const FlagRelationship& entry : kFlagRelationships) {
        if ((static_cast<std::uint32_t>(flags) & entry.flag) != 0 &&
            entry.relationship == relationship) {
            return true;
        }
    }
    return false;
}

std::vector<account::FriendEntry> friends_list(Interface* self) {
    account::Friends* friends = self->client->connection().friends();
    return friends == nullptr ? std::vector<account::FriendEntry>() : friends->list();
}

std::optional<account::Persona> persona_of(Interface* self, SteamId user) {
    account::Personas* personas = self->client->connection().personas();
    return personas == nullptr ? std::nullopt : personas->persona(user.value);
}

const char* FUMAROLE_THISCALL persona_name(Interface* self) {
    return self->client->persona_name();
}

int FUMAROLE_THISCALL friend_count(Interface* self, int flags) {
    int count = 0;
    for (const account::FriendEntry& entry : friends_list(self)) {
        count += selected(entry.relationship, flags) ? 1 : 0;
    }
    if (self->client->first_call("GetFriendCount")) {
        lucent::info("steamclient", "GetFriendCount({:#x}) -> {}", flags, count);
    }
    return count;
}

Returned<SteamId>* FUMAROLE_THISCALL friend_by_index(Interface* self, Returned<SteamId>* out,
                                                     int index, int flags) {
    out->value.value = 0;
    int seen = 0;
    for (const account::FriendEntry& entry : friends_list(self)) {
        if (selected(entry.relationship, flags) && seen++ == index) {
            out->value.value = entry.steam_id;
            break;
        }
    }
    return out;
}

int FUMAROLE_THISCALL friend_relationship(Interface* self, SteamId user) {
    account::Friends* friends = self->client->connection().friends();
    return static_cast<int>(friends == nullptr ? Relationship::None
                                               : friends->relationship(user.value));
}

bool FUMAROLE_THISCALL has_friend(Interface* self, SteamId user, int flags) {
    account::Friends* friends = self->client->connection().friends();
    return friends != nullptr && selected(friends->relationship(user.value), flags);
}

int FUMAROLE_THISCALL friend_persona_state(Interface* self, SteamId user) {
    std::optional<account::Persona> persona = persona_of(self, user);
    return persona ? static_cast<int>(persona->state) : 0;
}

bool FUMAROLE_THISCALL friend_game_played(Interface* self, SteamId user, FriendGameInfo* out) {
    std::optional<account::Persona> persona = persona_of(self, user);
    if (!persona || persona->game_id == 0) {
        return false;
    }
    if (out != nullptr) {
        *out = FriendGameInfo{persona->game_id, persona->game_server_ip, persona->game_server_port,
                              persona->query_port, SteamId{persona->lobby}};
    }
    return true;
}

const char* FUMAROLE_THISCALL friend_persona_name(Interface* self, SteamId user) {
    Connection& connection = self->client->connection();
    if (user.value == connection.steam_id()) {
        return self->client->persona_name();
    }
    account::Personas* personas = connection.personas();
    if (personas == nullptr) {
        return kUnknownName;
    }
    if (std::optional<std::string> name = personas->name(user.value)) {
        return self->client->kept(std::move(*name));
    }
    std::array<std::uint64_t, 1> asked{user.value};
    personas->request(asked);
    return kUnknownName;
}

// True while the name is being fetched; PersonaStateChange_t follows. False if already known.
bool FUMAROLE_THISCALL request_user_information(Interface* self, SteamId user, bool /*name_only*/) {
    Connection& connection = self->client->connection();
    account::Personas* personas = connection.personas();
    if (personas == nullptr || user.value == connection.steam_id() || personas->name(user.value)) {
        return false;
    }
    std::array<std::uint64_t, 1> asked{user.value};
    personas->request(asked);
    return true;
}

} // namespace

std::vector<ServedMethod> friends_methods() {
    return {
        serve("GetPersonaName", &persona_name),
        serve("GetFriendCount", &friend_count),
        serve_returning<&friend_by_index>("GetFriendByIndex"),
        serve("GetFriendRelationship", &friend_relationship),
        serve("HasFriend", &has_friend),
        serve("GetFriendPersonaState", &friend_persona_state),
        serve("GetFriendGamePlayed", &friend_game_played),
        serve("GetFriendPersonaName", &friend_persona_name),
        serve("RequestUserInformation", &request_user_information),
    };
}

} // namespace fumarole::steamclient
