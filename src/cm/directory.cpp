#include "cm/directory.h"

#include "kv/key_values.h"

#include <curl/curl.h>

#include <stdexcept>

namespace fumarole::cm {

namespace {

constexpr const char* kDirectoryUrl =
    "https://api.steampowered.com/ISteamDirectory/GetCMListForConnect/v1/?cellid=0&format=vdf";

size_t append_body(char* data, size_t size, size_t count, void* user) {
    static_cast<std::string*>(user)->append(data, size * count);
    return size * count;
}

std::string http_get(const char* url) {
    CURL* curl = curl_easy_init();
    if (curl == nullptr) {
        throw std::runtime_error("curl_easy_init failed");
    }
    std::string body;
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, append_body);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    CURLcode rc = curl_easy_perform(curl);
    curl_easy_cleanup(curl);
    if (rc != CURLE_OK) {
        throw std::runtime_error(std::string("GET ") + url + " failed: " + curl_easy_strerror(rc));
    }
    return body;
}

} // namespace

std::vector<std::string> websocket_servers() {
    kv::Node root = kv::parse_text(http_get(kDirectoryUrl));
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
