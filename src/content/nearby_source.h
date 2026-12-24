#pragma once

#include "content/manifest.h"
#include "net/http_client.h"

#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fumarole::content {

// A copy of the game within reach (another device on the network has it installed), asked for a
// chunk's bytes before Steam's content servers are: `GET <base>/<file in the game>` with a `Range`.
// Its copy may be older, changed or incomplete, so a chunk counts only when its SHA-1 is the
// manifest's. Shared by the download threads, each with its own client.
class NearbySource {
  public:
    // `base` is a URL without a slash at its end; empty for none.
    explicit NearbySource(std::string base);

    // The chunk's bytes as `file` holds them there at `offset`; nothing when Steam has to give
    // them.
    std::optional<std::vector<std::uint8_t>> chunk(net::HttpClient& http, std::string_view file,
                                                   std::uint64_t offset, const ChunkData& chunk);

  private:
    bool worth_asking(const std::string& path);
    void missed(const std::string& path);

    std::string base_;
    // Failures to answer at all, in a row; too many end the asking.
    std::atomic<unsigned> failures_{0};
    std::mutex mutex_;
    // Chunks each file did not have; a file that lacks several differs from the manifest's.
    std::map<std::string, unsigned> misses_;
};

} // namespace fumarole::content
