#include "steamclient/client.h"
#include "steamclient/served.h"

#include <lucent/log.h>

// ISteamNetworking and ISteamNetworkingUtils: fumarole has no P2P or relay network; settings are
// accepted and ping data is never available.
namespace fumarole::steamclient {

namespace {

// Documented to always return true.
bool FUMAROLE_THISCALL allow_p2p_packet_relay(Interface* self, bool allow) {
    if (self->client->first_call("AllowP2PPacketRelay")) {
        lucent::info("steamclient", "AllowP2PPacketRelay({}) -> true (no P2P network)", allow);
    }
    return true;
}

// False: no ping data of any age, and none will be measured.
bool FUMAROLE_THISCALL check_ping_data_up_to_date(Interface* self, float /*max_age*/) {
    if (self->client->first_call("CheckPingDataUpToDate")) {
        lucent::info("steamclient", "CheckPingDataUpToDate -> false (no relay network)");
    }
    return false;
}

} // namespace

std::vector<ServedMethod> networking_methods() {
    return {
        serve("AllowP2PPacketRelay", &allow_p2p_packet_relay),
    };
}

std::vector<ServedMethod> networking_utils_methods() {
    return {
        serve("CheckPingDataUpToDate", &check_ping_data_up_to_date),
    };
}

} // namespace fumarole::steamclient
