#include "steamclient/workshop_queries.h"

#include <iterator>
#include <utility>

namespace fumarole::steamclient {

namespace {

template <class Response> QueryAnswer answer_of(Response response) {
    QueryAnswer answer;
    answer.items.assign(std::make_move_iterator(response.mutable_publishedfiledetails()->begin()),
                        std::make_move_iterator(response.mutable_publishedfiledetails()->end()));
    answer.total = response.total();
    return answer;
}

QueryAnswer ask(workshop::PublishedFiles& files, const CPublishedFile_QueryFiles_Request& request) {
    CPublishedFile_QueryFiles_Response response = files.query(request);
    std::string cursor = response.next_cursor();
    QueryAnswer answer = answer_of(std::move(response));
    answer.next_cursor = std::move(cursor);
    return answer;
}

QueryAnswer ask(workshop::PublishedFiles& files,
                const CPublishedFile_GetUserFiles_Request& request) {
    return answer_of(files.user_files(request));
}

QueryAnswer ask(workshop::PublishedFiles& files, const CPublishedFile_GetDetails_Request& request) {
    QueryAnswer answer;
    answer.items = files.details(request);
    answer.total = static_cast<std::uint32_t>(answer.items.size());
    return answer;
}

} // namespace

QueryAnswer send(workshop::PublishedFiles& files, const QueryRequest& request) {
    return std::visit(
        [&files](const auto& asked) {
            return ask(files, asked);
        },
        request);
}

std::uint64_t WorkshopQueries::create(QueryRequest request) {
    std::lock_guard lock(mutex_);
    const std::uint64_t query = next_++;
    queries_[query].request = std::move(request);
    return query;
}

bool WorkshopQueries::change(std::uint64_t query,
                             const std::function<void(QueryRequest&)>& change) {
    std::lock_guard lock(mutex_);
    const auto found = queries_.find(query);
    if (found == queries_.end() || found->second.sent) {
        return false;
    }
    change(found->second.request);
    return true;
}

std::optional<QueryRequest> WorkshopQueries::begin(std::uint64_t query) {
    std::lock_guard lock(mutex_);
    const auto found = queries_.find(query);
    if (found == queries_.end()) {
        return std::nullopt;
    }
    found->second.sent = true;
    return found->second.request;
}

void WorkshopQueries::finish(std::uint64_t query, QueryAnswer answer) {
    std::lock_guard lock(mutex_);
    const auto found = queries_.find(query);
    if (found == queries_.end()) {
        return;
    }
    found->second.items.clear();
    for (PublishedFileDetails& item : answer.items) {
        found->second.items.push_back(
            std::make_shared<const PublishedFileDetails>(std::move(item)));
    }
}

bool WorkshopQueries::release(std::uint64_t query) {
    std::lock_guard lock(mutex_);
    return queries_.erase(query) > 0;
}

std::shared_ptr<const PublishedFileDetails> WorkshopQueries::item(std::uint64_t query,
                                                                  std::uint32_t index) {
    std::lock_guard lock(mutex_);
    const auto found = queries_.find(query);
    return found != queries_.end() && index < found->second.items.size()
               ? found->second.items[index]
               : nullptr;
}

} // namespace fumarole::steamclient
