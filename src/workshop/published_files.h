#pragma once

#include "account/session.h"
#include "cm/client.h"

#include <steammessages_cloud.steamclient.pb.h>
#include <steammessages_publishedfile.steamclient.pb.h>

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace fumarole::workshop {

// EWorkshopFileType of a collection: a list of other items, with nothing of its own to download.
inline constexpr std::uint32_t kCollectionFile = 2;

struct SubscribedItems {
    std::vector<PublishedFileDetails> items;
    // Whether Steam gave every item it counts; only then is an item left out unsubscribed.
    bool complete = false;
};

// Steam's PublishedFile service for the signed-in account: Workshop items listed, searched, read
// and subscribed to. Each call throws when Steam refuses it.
class PublishedFiles {
  public:
    explicit PublishedFiles(account::Session& session)
        : client_(session.client()), steam_id_(session.steam_id()) {
    }

    // The items of `app_id` the account is subscribed to, newest subscription first.
    SubscribedItems subscribed(std::uint32_t app_id);
    std::vector<PublishedFileDetails> details(const CPublishedFile_GetDetails_Request& request);
    CPublishedFile_QueryFiles_Response query(const CPublishedFile_QueryFiles_Request& request);
    // The account's own list `request.type()` names.
    CPublishedFile_GetUserFiles_Response user_files(CPublishedFile_GetUserFiles_Request request);

    // These return Steam's EResult.
    int subscribe(std::uint32_t app_id, std::uint64_t item);
    int unsubscribe(std::uint32_t app_id, std::uint64_t item);
    int vote(std::uint64_t item, bool up);

    // The account's own vote on an item.
    CPublishedFile_GetUserVoteSummary_Response::VoteSummary own_vote(std::uint64_t item);
    // Name, size, owner and address of a file uploaded to Steam's cloud, by its UGC handle.
    CCloud_UserFile uploaded_file(std::uint32_t app_id, std::uint64_t handle);

  private:
    cm::Client& client_;
    std::uint64_t steam_id_;
};

} // namespace fumarole::workshop
