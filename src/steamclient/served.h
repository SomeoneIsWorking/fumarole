#pragma once

#include "steamclient/vtable.h"

#include <vector>

namespace fumarole::steamclient {

// The methods fumarole answers for an interface version; every other slot is a recorded gap.
std::vector<ServedMethod> served_methods(const InterfaceSpec& spec);

std::vector<ServedMethod> client_methods();
std::vector<ServedMethod> user_methods(const InterfaceSpec& spec);
std::vector<ServedMethod> user_stats_methods();
std::vector<ServedMethod> leaderboard_methods();
std::vector<ServedMethod> remote_storage_methods();
std::vector<ServedMethod> networking_methods();
std::vector<ServedMethod> networking_utils_methods();
std::vector<ServedMethod> controller_methods();
std::vector<ServedMethod> input_methods();
std::vector<ServedMethod> inventory_methods();
std::vector<ServedMethod> apps_methods();
std::vector<ServedMethod> game_server_methods();
std::vector<ServedMethod> utils_methods();
std::vector<ServedMethod> friends_methods();
std::vector<ServedMethod> app_ticket_methods();

} // namespace fumarole::steamclient
