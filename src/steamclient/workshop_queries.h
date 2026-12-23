#pragma once

#include "workshop/published_files.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace fumarole::steamclient {

// A Workshop query a game builds: a search of an app's items, one user's list, or named items.
using QueryRequest =
    std::variant<CPublishedFile_QueryFiles_Request, CPublishedFile_GetUserFiles_Request,
                 CPublishedFile_GetDetails_Request>;

struct QueryAnswer {
    std::vector<PublishedFileDetails> items;
    std::uint32_t total = 0;
    std::string next_cursor;
};

QueryAnswer send(workshop::PublishedFiles& files, const QueryRequest& request);

// ISteamUGC's query handles: each a request while the game builds it, then its answer until the
// game releases it. Safe from any thread.
class WorkshopQueries {
  public:
    std::uint64_t create(QueryRequest request);
    // Changes a request not sent yet; false for an unknown or sent one.
    bool change(std::uint64_t query, const std::function<void(QueryRequest&)>& change);
    std::optional<QueryRequest> begin(std::uint64_t query);
    void finish(std::uint64_t query, QueryAnswer answer);
    bool release(std::uint64_t query);
    // One item of a query's answer; null when there is none.
    std::shared_ptr<const PublishedFileDetails> item(std::uint64_t query, std::uint32_t index);

  private:
    struct Query {
        QueryRequest request;
        bool sent = false;
        std::vector<std::shared_ptr<const PublishedFileDetails>> items;
    };

    std::mutex mutex_;
    std::map<std::uint64_t, Query> queries_;
    std::uint64_t next_ = 1;
};

} // namespace fumarole::steamclient
