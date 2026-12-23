#include "workshop/published_files.h"

#include <algorithm>
#include <chrono>
#include <set>
#include <stdexcept>

namespace fumarole::workshop {

namespace {

constexpr auto kCallTimeout = std::chrono::seconds(30);
constexpr std::uint32_t kPageSize = 100;
// EUCMListType of the account's subscriptions.
constexpr std::uint32_t kSubscriptionList = 1;

template <class Response>
Response answer(cm::Client& client, const char* method, const google::protobuf::MessageLite& body) {
    const cm::Packet packet = client.call_service(method, body, true, kCallTimeout);
    if (packet.eresult() != cm::kResultOk) {
        throw std::runtime_error(std::string(method) + " refused with EResult " +
                                 std::to_string(packet.eresult()));
    }
    return packet.parse<Response>();
}

} // namespace

SubscribedItems PublishedFiles::subscribed(std::uint32_t app_id) {
    SubscribedItems found;
    std::set<std::uint64_t> seen;
    CPublishedFile_GetUserFiles_Request request;
    request.set_appid(app_id);
    request.set_type("mysubscriptions");
    request.set_numperpage(kPageSize);
    request.set_return_tags(true);
    request.set_strip_description_bbcode(true);
    for (std::uint32_t page = 1;; ++page) {
        request.set_page(page);
        CPublishedFile_GetUserFiles_Response response = user_files(request);
        for (PublishedFileDetails& item : *response.mutable_publishedfiledetails()) {
            if (seen.insert(item.publishedfileid()).second) {
                found.items.push_back(std::move(item));
            }
        }
        found.complete = seen.size() >= response.total();
        if (found.complete || response.publishedfiledetails().empty()) {
            std::ranges::stable_sort(found.items, std::ranges::greater{},
                                     &PublishedFileDetails::time_subscribed);
            return found;
        }
    }
}

std::vector<PublishedFileDetails>
PublishedFiles::details(const CPublishedFile_GetDetails_Request& request) {
    auto response =
        answer<CPublishedFile_GetDetails_Response>(client_, "PublishedFile.GetDetails#1", request);
    return {std::make_move_iterator(response.mutable_publishedfiledetails()->begin()),
            std::make_move_iterator(response.mutable_publishedfiledetails()->end())};
}

CPublishedFile_QueryFiles_Response
PublishedFiles::query(const CPublishedFile_QueryFiles_Request& request) {
    return answer<CPublishedFile_QueryFiles_Response>(client_, "PublishedFile.QueryFiles#1",
                                                      request);
}

CPublishedFile_GetUserFiles_Response
PublishedFiles::user_files(CPublishedFile_GetUserFiles_Request request) {
    request.set_steamid(steam_id_);
    return answer<CPublishedFile_GetUserFiles_Response>(client_, "PublishedFile.GetUserFiles#1",
                                                        request);
}

int PublishedFiles::subscribe(std::uint32_t app_id, std::uint64_t item) {
    CPublishedFile_Subscribe_Request request;
    request.set_publishedfileid(item);
    request.set_list_type(kSubscriptionList);
    request.set_appid(static_cast<std::int32_t>(app_id));
    request.set_notify_client(true);
    return client_.call_service("PublishedFile.Subscribe#1", request, true, kCallTimeout).eresult();
}

int PublishedFiles::unsubscribe(std::uint32_t app_id, std::uint64_t item) {
    CPublishedFile_Unsubscribe_Request request;
    request.set_publishedfileid(item);
    request.set_list_type(kSubscriptionList);
    request.set_appid(static_cast<std::int32_t>(app_id));
    request.set_notify_client(true);
    return client_.call_service("PublishedFile.Unsubscribe#1", request, true, kCallTimeout)
        .eresult();
}

int PublishedFiles::vote(std::uint64_t item, bool up) {
    CPublishedFile_Vote_Request request;
    request.set_publishedfileid(item);
    request.set_vote_up(up);
    return client_.call_service("PublishedFile.Vote#1", request, true, kCallTimeout).eresult();
}

CPublishedFile_GetUserVoteSummary_Response::VoteSummary
PublishedFiles::own_vote(std::uint64_t item) {
    CPublishedFile_GetUserVoteSummary_Request request;
    request.add_publishedfileids(item);
    const auto response = answer<CPublishedFile_GetUserVoteSummary_Response>(
        client_, "PublishedFile.GetUserVoteSummary#1", request);
    return response.summaries().empty() ? CPublishedFile_GetUserVoteSummary_Response::VoteSummary()
                                        : response.summaries(0);
}

CCloud_UserFile PublishedFiles::uploaded_file(std::uint32_t app_id, std::uint64_t handle) {
    CCloud_GetFileDetails_Request request;
    request.set_ugcid(handle);
    request.set_appid(app_id);
    return answer<CCloud_GetFileDetails_Response>(client_, "Cloud.GetFileDetails#1", request)
        .details();
}

} // namespace fumarole::workshop
