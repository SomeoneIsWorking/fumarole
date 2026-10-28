#include "steamclient/served.h"

namespace fumarole::steamclient {

std::vector<ServedMethod> served_methods(std::string_view family) {
    if (family == "ISteamClient") {
        return client_methods();
    }
    if (family == "ISteamUser") {
        return user_methods();
    }
    if (family == "ISteamApps") {
        return apps_methods();
    }
    if (family == "ISteamUtils") {
        return utils_methods();
    }
    if (family == "ISteamFriends") {
        return friends_methods();
    }
    if (family == "ISteamAppTicket") {
        return app_ticket_methods();
    }
    return {};
}

} // namespace fumarole::steamclient
