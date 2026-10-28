#include "steamclient/client.h"
#include "steamclient/served.h"

// ISteamFriends: the signed-in account's own persona; friends and presence are not served.
namespace fumarole::steamclient {

namespace {

const char* FUMAROLE_THISCALL persona_name(Interface* self) {
    return self->client->persona_name();
}

} // namespace

std::vector<ServedMethod> friends_methods() {
    return {
        serve("GetPersonaName", &persona_name),
    };
}

} // namespace fumarole::steamclient
