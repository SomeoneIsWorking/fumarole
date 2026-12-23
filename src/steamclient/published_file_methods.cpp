#include "steamclient/client.h"
#include "steamclient/published_file_text.h"
#include "steamclient/served.h"
#include "steamclient/worker_call.h"

#include <lucent/log.h>
#include <lucent/text.h>

#include <algorithm>
#include <fstream>
#include <span>
#include <string>
#include <utility>
#include <vector>

// ISteamRemoteStorage's published files: the Workshop as games saw it before ISteamUGC, and the
// single uploaded files (UGC handles) it hands out. Publishing is not served.
namespace fumarole::steamclient {

namespace {

SteamAPICall change_subscription(Interface* self, std::uint64_t item, bool subscribe) {
    WorkshopItems& items = self->client->workshop();
    const AppId app = self->client->app_id();
    const std::string what =
        (subscribe ? "SubscribeItem(" : "UnsubscribeItem(") + std::to_string(item) + ")";
    return worker_call(self, &Connection::published_files,
                       subscribe ? kRemoteStorageSubscribePublishedFile
                                 : kRemoteStorageUnsubscribePublishedFile,
                       PublishedFileResultPayload{cm::kResultFail, item}, what,
                       [&items, app, item, subscribe, what = what](workshop::PublishedFiles& files,
                                                                   Connection& /*session*/) {
                           const int result = subscribe ? files.subscribe(app, item)
                                                        : files.unsubscribe(app, item);
                           lucent::info("steamclient", "{} -> EResult {} from Steam", what, result);
                           if (result == cm::kResultOk && subscribe) {
                               items.subscribed_to(item);
                           } else if (result == cm::kResultOk) {
                               items.unsubscribed_from(item);
                           }
                           return PublishedFileResultPayload{result, item};
                       });
}

SteamAPICall FUMAROLE_THISCALL enumerate_subscribed(Interface* self, std::uint32_t start) {
    const std::vector<workshop::StoredItem> items = self->client->workshop().subscribed();
    EnumerateUserSubscribedFilesPayload payload{};
    payload.result = cm::kResultOk;
    payload.total = static_cast<std::int32_t>(items.size());
    for (std::size_t i = start; i < items.size() && i - start < kEnumeratedFiles; ++i) {
        payload.items[i - start] = items[i].id;
        payload.subscribed[i - start] = items[i].subscribed;
        ++payload.returned;
    }
    lucent::info("steamclient", "EnumerateUserSubscribedFiles({}) -> {} of {}", start,
                 payload.returned, payload.total);
    Callbacks& callbacks = self->client->callbacks();
    const SteamAPICall call = callbacks.start_call();
    callbacks.complete_call(call, kRemoteStorageEnumerateUserSubscribedFiles, payload);
    return call;
}

SteamAPICall FUMAROLE_THISCALL enumerate_published(Interface* self, std::uint32_t start) {
    const AppId app = self->client->app_id();
    EnumerateUserPublishedFilesPayload failed{};
    failed.result = cm::kResultFail;
    return worker_call(
        self, &Connection::published_files, kRemoteStorageEnumerateUserPublishedFiles, failed,
        "EnumerateUserPublishedFiles(" + std::to_string(start) + ")",
        [app, start](workshop::PublishedFiles& files, Connection& /*session*/) {
            CPublishedFile_GetUserFiles_Request request;
            request.set_appid(app);
            request.set_type("myfiles");
            request.set_startindex_override(start);
            request.set_numperpage(kEnumeratedFiles);
            const auto response = files.user_files(request);
            EnumerateUserPublishedFilesPayload payload{};
            payload.result = cm::kResultOk;
            payload.total = static_cast<std::int32_t>(response.total());
            for (const PublishedFileDetails& item : response.publishedfiledetails()) {
                if (payload.returned == kEnumeratedFiles) {
                    break;
                }
                payload.items[payload.returned++] = item.publishedfileid();
            }
            return payload;
        });
}

void add_tags(const StringArray* tags, CPublishedFile_QueryFiles_Request& request) {
    if (tags != nullptr && tags->strings != nullptr && tags->count > 0) {
        for (const char* tag : std::span(tags->strings, static_cast<std::size_t>(tags->count))) {
            request.add_requiredtags(tag != nullptr ? tag : "");
        }
    }
}

// Steamworks' own argument order.
// NOLINTBEGIN(bugprone-easily-swappable-parameters)
SteamAPICall FUMAROLE_THISCALL enumerate_workshop(Interface* self, std::uint32_t type,
                                                  std::uint32_t start, std::uint32_t count,
                                                  std::uint32_t days, const StringArray* tags,
                                                  const StringArray* user_tags) {
    // NOLINTEND(bugprone-easily-swappable-parameters)
    // EWorkshopEnumerationType (by vote, recent, trending, then lists of friends') as
    // EPublishedFileQueryType.
    constexpr std::uint32_t kTypes[] = {0, 1, 3, 4, 4, 5, 7};
    CPublishedFile_QueryFiles_Request request;
    request.set_query_type(type < std::size(kTypes) ? kTypes[type] : 0);
    request.set_appid(self->client->app_id());
    request.set_numperpage(std::clamp<std::uint32_t>(count, 1, kEnumeratedFiles));
    request.set_page(start / request.numperpage() + 1);
    request.set_days(days);
    request.set_return_vote_data(true);
    add_tags(tags, request);
    add_tags(user_tags, request);
    EnumerateWorkshopFilesPayload failed{};
    failed.result = cm::kResultFail;
    return worker_call(self, &Connection::published_files, kRemoteStorageEnumerateWorkshopFiles,
                       failed, "EnumeratePublishedWorkshopFiles(" + std::to_string(type) + ")",
                       [request, start](workshop::PublishedFiles& files, Connection& /*session*/) {
                           const auto response = files.query(request);
                           EnumerateWorkshopFilesPayload payload{};
                           payload.result = cm::kResultOk;
                           payload.total = static_cast<std::int32_t>(response.total());
                           payload.app = request.appid();
                           payload.start = start;
                           for (const PublishedFileDetails& item :
                                response.publishedfiledetails()) {
                               if (payload.returned == kEnumeratedFiles) {
                                   break;
                               }
                               payload.scores[payload.returned] = item.vote_data().score();
                               payload.items[payload.returned++] = item.publishedfileid();
                           }
                           return payload;
                       });
}

PublishedFileDetailsPayload details_payload(const PublishedFileDetails& item) {
    PublishedFileDetailsPayload out{};
    out.result = static_cast<std::int32_t>(item.result());
    out.item = item.publishedfileid();
    out.creator_app = item.creator_appid();
    out.consumer_app = item.consumer_appid();
    copy_text(item.title(), out.title);
    copy_text(description_of(item), out.description);
    out.file = item.hcontent_file();
    out.preview_file = item.hcontent_preview();
    out.owner = SteamId{item.creator()};
    out.created = item.time_created();
    out.updated = item.time_updated();
    out.visibility = static_cast<std::int32_t>(item.visibility());
    out.banned = item.banned();
    out.tags_truncated = !copy_text(joined_tags(item), out.tags);
    copy_text(item.filename(), out.file_name);
    out.file_size = clamped_size(item.file_size());
    out.preview_file_size = clamped_size(item.preview_file_size());
    copy_text(item.url(), out.url);
    out.file_type = static_cast<std::int32_t>(item.file_type());
    out.accepted_for_use = item.workshop_accepted();
    return out;
}

// One item's details as Steam has them; throws when it has none.
PublishedFileDetails item_details(workshop::PublishedFiles& files, std::uint64_t item) {
    CPublishedFile_GetDetails_Request request;
    request.add_publishedfileids(item);
    request.set_includetags(true);
    request.set_includevotes(true);
    std::vector<PublishedFileDetails> found = files.details(request);
    if (found.empty()) {
        throw std::runtime_error("Steam knows no item " + std::to_string(item));
    }
    return std::move(found.front());
}

SteamAPICall FUMAROLE_THISCALL current_file_details(Interface* self, std::uint64_t item) {
    PublishedFileDetailsPayload failed{};
    failed.result = cm::kResultFail;
    failed.item = item;
    return worker_call(self, &Connection::published_files, kRemoteStorageGetPublishedFileDetails,
                       failed, "GetPublishedFileDetails(" + std::to_string(item) + ")",
                       [item](workshop::PublishedFiles& files, Connection& /*session*/) {
                           return details_payload(item_details(files, item));
                       });
}

SteamAPICall FUMAROLE_THISCALL published_file_details(Interface* self, std::uint64_t item,
                                                      std::uint32_t /*max_age*/) {
    return current_file_details(self, item);
}

SteamAPICall FUMAROLE_THISCALL published_item_votes(Interface* self, std::uint64_t item) {
    return worker_call(
        self, &Connection::published_files, kRemoteStorageGetPublishedItemVoteDetails,
        PublishedItemVotesPayload{cm::kResultFail, item, 0, 0, 0, 0},
        "GetPublishedItemVoteDetails(" + std::to_string(item) + ")",
        [item](workshop::PublishedFiles& files, Connection& /*session*/) {
            const PublishedFileDetails found = item_details(files, item);
            const PublishedFileDetails::VoteData& votes = found.vote_data();
            return PublishedItemVotesPayload{cm::kResultOk,
                                             item,
                                             static_cast<std::int32_t>(votes.votes_up()),
                                             static_cast<std::int32_t>(votes.votes_down()),
                                             static_cast<std::int32_t>(found.num_reports()),
                                             votes.score()};
        });
}

SteamAPICall FUMAROLE_THISCALL own_vote(Interface* self, std::uint64_t item) {
    return worker_call(self, &Connection::published_files, kRemoteStorageUserVoteDetails,
                       UserVoteDetailsPayload{cm::kResultFail, item, 0},
                       "GetUserPublishedItemVoteDetails(" + std::to_string(item) + ")",
                       [item](workshop::PublishedFiles& files, Connection& /*session*/) {
                           const auto vote = files.own_vote(item);
                           // EWorkshopVote: none, for, against, later.
                           const std::int32_t value = vote.vote_for()       ? 1
                                                      : vote.vote_against() ? 2
                                                      : vote.vote_later()   ? 3
                                                                            : 0;
                           return UserVoteDetailsPayload{cm::kResultOk, item, value};
                       });
}

SteamAPICall FUMAROLE_THISCALL download_ugc_now(Interface* self, std::uint64_t file) {
    const SteamAPICall call = self->client->callbacks().start_call();
    self->client->workshop().download_file(call, file, std::nullopt);
    return call;
}

SteamAPICall FUMAROLE_THISCALL download_ugc(Interface* self, std::uint64_t file,
                                            std::uint32_t /*priority*/) {
    return download_ugc_now(self, file);
}

SteamAPICall FUMAROLE_THISCALL download_ugc_to(Interface* self, std::uint64_t file,
                                               const char* location, std::uint32_t /*priority*/) {
    if (location == nullptr) {
        return kInvalidApiCall;
    }
    const std::string_view path(location);
    const SteamAPICall call = self->client->callbacks().start_call();
    self->client->workshop().download_file(
        call, file, std::filesystem::path(std::u8string(path.begin(), path.end())));
    return call;
}

bool FUMAROLE_THISCALL ugc_details(Interface* self, std::uint64_t file, AppId* app, char** name,
                                   std::int32_t* size, SteamId* owner) {
    const std::optional<UploadedFile> found = self->client->workshop().file(file);
    if (!found) {
        return false;
    }
    if (app != nullptr) {
        *app = found->app;
    }
    if (name != nullptr) {
        // The game reads it only; the interface is not const-correct.
        *name = const_cast<char*>(self->client->kept(found->name));
    }
    if (size != nullptr) {
        *size = clamped_size(found->size);
    }
    if (owner != nullptr) {
        *owner = SteamId{found->owner};
    }
    return true;
}

bool FUMAROLE_THISCALL ugc_progress(Interface* self, std::uint64_t file, std::int32_t* done,
                                    std::int32_t* total) {
    const std::optional<UploadedFile> found = self->client->workshop().file(file);
    if (!found) {
        return false;
    }
    for (std::int32_t* out : {done, total}) {
        if (out != nullptr) {
            *out = clamped_size(found->size);
        }
    }
    return true;
}

std::int32_t FUMAROLE_THISCALL read_ugc_at(Interface* self, std::uint64_t file, void* data,
                                           std::int32_t size, std::uint32_t offset) {
    const std::optional<UploadedFile> found = self->client->workshop().file(file);
    if (!found || data == nullptr || size < 0) {
        return -1;
    }
    std::ifstream in(found->path, std::ios::binary);
    if (!in.seekg(offset)) {
        return -1;
    }
    in.read(static_cast<char*>(data), size);
    return static_cast<std::int32_t>(in.gcount());
}

std::int32_t FUMAROLE_THISCALL read_ugc_whole(Interface* self, std::uint64_t file, void* data,
                                              std::int32_t size) {
    return read_ugc_at(self, file, data, size, 0);
}

std::int32_t FUMAROLE_THISCALL read_ugc(Interface* self, std::uint64_t file, void* data,
                                        std::int32_t size, std::uint32_t offset,
                                        std::uint32_t /*action*/) {
    return read_ugc_at(self, file, data, size, offset);
}

} // namespace

SteamAPICall FUMAROLE_THISCALL subscribe_item(Interface* self, std::uint64_t item) {
    return change_subscription(self, item, true);
}

SteamAPICall FUMAROLE_THISCALL unsubscribe_item(Interface* self, std::uint64_t item) {
    return change_subscription(self, item, false);
}

std::vector<ServedMethod> published_file_methods(const InterfaceSpec& spec) {
    const int version = interface_version(spec);
    return {
        serve("SubscribePublishedFile", &subscribe_item),
        serve("UnsubscribePublishedFile", &unsubscribe_item),
        serve("EnumerateUserSubscribedFiles", &enumerate_subscribed),
        serve("EnumerateUserPublishedFiles", &enumerate_published),
        serve("EnumeratePublishedWorkshopFiles", &enumerate_workshop),
        version < 11 ? serve("GetPublishedFileDetails", &current_file_details)
                     : serve("GetPublishedFileDetails", &published_file_details),
        serve("GetPublishedItemVoteDetails", &published_item_votes),
        serve("GetUserPublishedItemVoteDetails", &own_vote),
        version < 10 ? serve("UGCDownload", &download_ugc_now)
                     : serve("UGCDownload", &download_ugc),
        serve("UGCDownloadToLocation", &download_ugc_to),
        serve("GetUGCDetails", &ugc_details),
        serve("GetUGCDownloadProgress", &ugc_progress),
        version < 9    ? serve("UGCRead", &read_ugc_whole)
        : version < 12 ? serve("UGCRead", &read_ugc_at)
                       : serve("UGCRead", &read_ugc),
    };
}

} // namespace fumarole::steamclient
