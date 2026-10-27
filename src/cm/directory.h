#pragma once

#include <string>
#include <vector>

namespace fumarole::cm {

// WebSocket CM endpoints ("host:port") from Steam's public directory, best first.
std::vector<std::string> websocket_servers();

} // namespace fumarole::cm
