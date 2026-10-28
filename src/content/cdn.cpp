#include "content/cdn.h"

#include <lucent/log.h>

#include <algorithm>
#include <stdexcept>

namespace fumarole::content {

namespace {

constexpr int kAttempts = 6;
constexpr auto kRequestTimeout = std::chrono::seconds(60);
constexpr long kHttpOk = 200;
constexpr long kHttpServerError = 500;
constexpr std::string_view kHexDigits = "0123456789abcdef";

} // namespace

ServerPool::ServerPool(std::vector<ContentServer> servers, std::uint32_t app_id) {
    for (ContentServer& server : servers) {
        bool allowed = server.allowed_apps.empty() ||
                       std::ranges::find(server.allowed_apps, app_id) != server.allowed_apps.end();
        if (allowed && (server.type == "SteamCache" || server.type == "CDN")) {
            servers_.push_back(std::move(server));
        }
    }
    if (servers_.empty()) {
        throw std::runtime_error("Steam listed no content server for app " +
                                 std::to_string(app_id));
    }
    std::ranges::stable_sort(servers_, [](const ContentServer& a, const ContentServer& b) {
        return a.weighted_load < b.weighted_load;
    });
    lucent::info("cdn", "{} content servers, first {}", servers_.size(), servers_.front().host);
}

ContentServer ServerPool::current() {
    std::lock_guard lock(mutex_);
    return servers_.front();
}

void ServerPool::demote(const std::string& host) {
    std::lock_guard lock(mutex_);
    if (servers_.size() > 1 && servers_.front().host == host) {
        std::rotate(servers_.begin(), servers_.begin() + 1, servers_.end());
        lucent::warn("cdn", "{} failed; next requests go to {}", host, servers_.front().host);
    }
}

std::string CdnClient::manifest(std::uint32_t depot_id, std::uint64_t manifest_id,
                                std::uint64_t request_code) {
    // Manifest format version 5 is the sectioned protobuf form.
    return get("depot/" + std::to_string(depot_id) + "/manifest/" + std::to_string(manifest_id) +
               "/5/" + std::to_string(request_code));
}

std::string CdnClient::chunk(std::uint32_t depot_id, const ChunkData& chunk) {
    std::string id;
    for (unsigned char byte : chunk.sha()) {
        id.push_back(kHexDigits[byte >> 4U]);
        id.push_back(kHexDigits[byte & 0xFU]);
    }
    return get("depot/" + std::to_string(depot_id) + "/chunk/" + id);
}

std::string CdnClient::get(const std::string& path) {
    std::string last_error;
    for (int attempt = 0; attempt < kAttempts; ++attempt) {
        ContentServer server = pool_.current();
        std::string url = (server.https ? "https://" : "http://") + server.host + "/" + path;
        net::HttpResponse response;
        try {
            response = http_.get(url, kRequestTimeout);
        } catch (const std::runtime_error& failure) {
            last_error = path;
            last_error.append(": ").append(failure.what());
            pool_.demote(server.host);
            continue;
        }
        if (response.status == kHttpOk) {
            return std::move(response.body);
        }
        last_error = path;
        last_error.append(": ").append(server.host).append(" answered HTTP ");
        last_error += std::to_string(response.status);
        if (response.status < kHttpServerError) {
            throw std::runtime_error(last_error);
        }
        pool_.demote(server.host);
    }
    throw std::runtime_error(last_error);
}

} // namespace fumarole::content
