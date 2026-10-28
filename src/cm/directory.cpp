#include "cm/directory.h"

#include "kv/key_values.h"
#include "net/http_client.h"

#include <stdexcept>

namespace fumarole::cm {

namespace {

constexpr const char* kDirectoryUrl =
    "https://api.steampowered.com/ISteamDirectory/GetCMListForConnect/v1/?cellid=0&format=vdf";

} // namespace

std::vector<std::string> websocket_servers() {
    net::HttpClient http;
    net::HttpResponse response = http.get(kDirectoryUrl, std::chrono::seconds(20));
    if (response.status != 200) {
        throw std::runtime_error("Steam directory answered HTTP " +
                                 std::to_string(response.status));
    }
    kv::Node root = kv::parse_text(response.body);
    const kv::Node* list = root.path("response/serverlist");
    std::vector<std::string> servers;
    if (list != nullptr) {
        for (const kv::Node& entry : list->children) {
            if (entry.text("type") == "websockets" && !entry.text("endpoint").empty()) {
                servers.emplace_back(entry.text("endpoint"));
            }
        }
    }
    if (servers.empty()) {
        throw std::runtime_error("Steam directory returned no WebSocket CM servers");
    }
    return servers;
}

} // namespace fumarole::cm
