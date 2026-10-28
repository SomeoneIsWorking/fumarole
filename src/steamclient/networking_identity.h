#pragma once

#include "steamclient/steam_types.h"

#include <string>

namespace fumarole::steamclient {

// A SteamNetworkingIdentity in its string form ("steamid:<id>", "ip:<addr>[:port]",
// "str:<text>", "gen:<hex>", ...), as GameNetworkingSockets' SteamNetworkingIdentity_ToString
// writes it; empty for a null or invalid identity.
std::string identity_string(const NetworkingIdentity* identity);

// The identity's type name for logs, never its value.
std::string identity_kind(const NetworkingIdentity* identity);

} // namespace fumarole::steamclient
