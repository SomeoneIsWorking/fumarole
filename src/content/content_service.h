#pragma once

#include "cm/client.h"
#include "content/depots.h"
#include "crypto/symmetric.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace fumarole::content {

using DepotKey = std::array<std::uint8_t, crypto::kSymmetricKeySize>;

struct ContentServer {
    std::string host;
    bool https = false;
    std::string type;
    float weighted_load = 0;
    std::vector<std::uint32_t> allowed_apps;
};

// What the CM hands out for downloads: depot keys, manifest request codes, content servers.
class ContentService {
  public:
    explicit ContentService(cm::Client& client) : client_(client) {
    }

    // Throws when Steam refuses (an unowned depot answers AccessDenied).
    DepotKey depot_key(std::uint32_t app_id, std::uint32_t depot_id);
    // A short-lived code that authorises downloading the depot's chosen public-branch manifest.
    std::uint64_t manifest_request_code(const DepotChoice& depot);
    // SteamPipe content servers for this cell, as GetServersForSteamPipe lists them.
    std::vector<ContentServer> servers(std::uint32_t cell_id);

  private:
    cm::Client& client_;
};

} // namespace fumarole::content
