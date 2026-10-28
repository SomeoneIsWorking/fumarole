#pragma once

#include "steamclient/vtable.h"

#include <string_view>
#include <vector>

namespace fumarole::steamclient {

// The methods fumarole answers, per interface family; every other slot is a recorded gap.
std::vector<ServedMethod> served_methods(std::string_view family);

std::vector<ServedMethod> client_methods();
std::vector<ServedMethod> user_methods();
std::vector<ServedMethod> apps_methods();
std::vector<ServedMethod> utils_methods();
std::vector<ServedMethod> friends_methods();
std::vector<ServedMethod> app_ticket_methods();

} // namespace fumarole::steamclient
