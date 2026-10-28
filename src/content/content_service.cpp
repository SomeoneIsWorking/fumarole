#include "content/content_service.h"

#include <steammessages_clientserver_2.pb.h>
#include <steammessages_contentsystem.steamclient.pb.h>

#include <algorithm>
#include <stdexcept>

namespace fumarole::content {

namespace {

constexpr auto kCallTimeout = std::chrono::seconds(30);
constexpr std::uint32_t kMaxServers = 20;

} // namespace

DepotKey ContentService::depot_key(std::uint32_t app_id, std::uint32_t depot_id) {
    CMsgClientGetDepotDecryptionKey request;
    request.set_depot_id(depot_id);
    request.set_app_id(app_id);
    auto response = client_.call(cm::EMsg::ClientGetDepotDecryptionKey, request, kCallTimeout)
                        .parse<CMsgClientGetDepotDecryptionKeyResponse>();
    if (response.eresult() != cm::kResultOk) {
        throw std::runtime_error("depot " + std::to_string(depot_id) +
                                 ": decryption key refused with EResult " +
                                 std::to_string(response.eresult()));
    }
    const std::string& bytes = response.depot_encryption_key();
    if (bytes.size() != crypto::kSymmetricKeySize) {
        throw std::runtime_error("depot " + std::to_string(depot_id) + ": key is " +
                                 std::to_string(bytes.size()) + " bytes, not 32");
    }
    DepotKey key{};
    std::copy(bytes.begin(), bytes.end(), key.begin());
    return key;
}

std::uint64_t ContentService::manifest_request_code(const DepotChoice& depot) {
    CContentServerDirectory_GetManifestRequestCode_Request request;
    request.set_app_id(depot.key_app_id);
    request.set_depot_id(depot.depot_id);
    request.set_manifest_id(depot.manifest_id);
    cm::Packet packet = client_.call_service("ContentServerDirectory.GetManifestRequestCode#1",
                                             request, true, kCallTimeout);
    if (packet.eresult() != cm::kResultOk) {
        throw std::runtime_error("depot " + std::to_string(depot.depot_id) +
                                 ": manifest request code refused with EResult " +
                                 std::to_string(packet.eresult()));
    }
    auto response = packet.parse<CContentServerDirectory_GetManifestRequestCode_Response>();
    if (response.manifest_request_code() == 0) {
        throw std::runtime_error("depot " + std::to_string(depot.depot_id) +
                                 ": Steam returned no manifest request code");
    }
    return response.manifest_request_code();
}

std::vector<ContentServer> ContentService::servers(std::uint32_t cell_id) {
    CContentServerDirectory_GetServersForSteamPipe_Request request;
    request.set_cell_id(cell_id);
    request.set_max_servers(kMaxServers);
    cm::Packet packet = client_.call_service("ContentServerDirectory.GetServersForSteamPipe#1",
                                             request, true, kCallTimeout);
    if (packet.eresult() != cm::kResultOk) {
        throw std::runtime_error("content server list refused with EResult " +
                                 std::to_string(packet.eresult()));
    }
    auto response = packet.parse<CContentServerDirectory_GetServersForSteamPipe_Response>();
    std::vector<ContentServer> out;
    for (const auto& server : response.servers()) {
        ContentServer entry;
        entry.host = server.vhost().empty() ? server.host() : server.vhost();
        entry.https = server.https_support() == "mandatory" || server.https_support() == "optional";
        entry.type = server.type();
        entry.weighted_load = server.weighted_load();
        entry.allowed_apps.assign(server.allowed_app_ids().begin(), server.allowed_app_ids().end());
        out.push_back(std::move(entry));
    }
    return out;
}

} // namespace fumarole::content
