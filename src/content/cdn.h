#pragma once

#include "content/content_service.h"
#include "content/manifest.h"
#include "net/http_client.h"

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace fumarole::content {

// The content servers usable for one app, least loaded first; a server that fails is moved to the
// back so the next request goes elsewhere. Shared by all download threads.
class ServerPool {
  public:
    ServerPool(std::vector<ContentServer> servers, std::uint32_t app_id);

    ContentServer current();
    void demote(const std::string& host);

  private:
    std::mutex mutex_;
    std::vector<ContentServer> servers_;
};

// One thread's connection to the content servers.
class CdnClient {
  public:
    explicit CdnClient(ServerPool& pool) : pool_(pool) {
    }

    // The zipped manifest; the request code authorises it.
    std::string manifest(std::uint32_t depot_id, std::uint64_t manifest_id,
                         std::uint64_t request_code);
    // The encrypted, compressed chunk as stored on the content server.
    std::string chunk(std::uint32_t depot_id, const ChunkData& chunk);

  private:
    // Tries other servers on a transport error or a 5xx; throws on 4xx or once attempts run out.
    std::string get(const std::string& path);

    ServerPool& pool_;
    net::HttpClient http_;
};

} // namespace fumarole::content
