#include "steamclient/client.h"
#include "steamclient/served.h"

#include <lucent/log.h>

#include <array>

// ISteamFriends: the signed-in account's own persona and other users' names from Steam; friends
// and presence are not served.
namespace fumarole::steamclient {

namespace {

// What Steam answers for a user whose name it has not sent yet.
constexpr const char* kUnknownName = "[unknown]";

const char* FUMAROLE_THISCALL persona_name(Interface* self) {
    return self->client->persona_name();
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
        serve("GetFriendPersonaName", &friend_persona_name),
        serve("RequestUserInformation", &request_user_information),
    };
}

} // namespace fumarole::steamclient
