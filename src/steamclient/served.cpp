#include "steamclient/served.h"

#include <string_view>

namespace fumarole::steamclient {

std::vector<ServedMethod> served_methods(const InterfaceSpec& spec) {
    std::string_view family = spec.family;
    if (family == "ISteamClient") {
        return client_methods();
    }
    if (family == "ISteamUser") {
        return user_methods(spec);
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
    if (family == "ISteamUserStats") {
        std::vector<ServedMethod> methods = user_stats_methods();
        std::vector<ServedMethod> leaderboards = leaderboard_methods();
        methods.insert(methods.end(), leaderboards.begin(), leaderboards.end());
        return methods;
    }
    if (family == "ISteamRemoteStorage") {
        return remote_storage_methods();
    }
    if (family == "ISteamNetworking") {
        return networking_methods();
    }
    if (family == "ISteamNetworkingUtils") {
        return networking_utils_methods();
    }
    if (family == "ISteamController") {
        return controller_methods();
    }
    if (family == "ISteamInput") {
        return input_methods();
    }
    if (family == "ISteamGameServer") {
        return game_server_methods();
    }
    if (family == "ISteamInventory") {
        return inventory_methods();
    }
    return {};
}

} // namespace fumarole::steamclient
