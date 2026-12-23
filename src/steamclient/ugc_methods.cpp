#include "steamclient/client.h"
#include "steamclient/published_file_text.h"
#include "steamclient/served.h"
#include "steamclient/worker_call.h"

#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// ISteamUGC: Workshop queries through Steam's PublishedFile service, and the subscribed items on
// this device. Creating and updating items is not served.
namespace fumarole::steamclient {

namespace {

constexpr std::uint32_t kResultsPerPage = 50;
// The account number a CSteamID of a person holds in its low 32 bits.
constexpr std::uint64_t kIndividualAccount = 0x0110000100000000ULL;

using ItemPointer = std::shared_ptr<const PublishedFileDetails>;

// EUGCQuery to EPublishedFileQueryType: the two part ways after NotYetRated.
std::uint32_t query_type(std::uint32_t ugc_query) {
    constexpr std::array<std::uint32_t, 20> kTypes = {0,  1,  2, 3,  4,  5,  6,  7,  8,  10,
                                                      11, 12, 9, 13, 14, 15, 16, 17, 18, 21};
    return ugc_query < kTypes.size() ? kTypes[ugc_query] : 0;
}

// EUGCMatchingUGCType to EPublishedFileInfoMatchingFileType.
std::uint32_t file_type(std::uint32_t matching) {
    constexpr std::array<std::uint32_t, 13> kTypes = {0,  17, 18, 1,  2,  3, 4,
                                                      10, 11, 12, 13, 15, 20};
    return matching < kTypes.size() ? kTypes[matching] : 0;
}

template <class Request> void set_default_returns(Request& request) {
    request.set_numperpage(kResultsPerPage);
    request.set_return_vote_data(true);
    request.set_return_tags(true);
    request.set_return_kv_tags(false);
    request.set_return_short_description(true);
}

std::uint64_t created(Interface* self, QueryRequest request, const std::string& what) {
    const std::uint64_t query = self->client->workshop_queries().create(std::move(request));
    lucent::info("steamclient", "{} -> query {}", what, query);
    return query;
}

std::uint64_t FUMAROLE_THISCALL create_user_query(Interface* self, std::uint32_t account,
                                                  std::uint32_t list, std::uint32_t matching,
                                                  std::uint32_t order, std::uint32_t creator_app,
                                                  std::uint32_t consumer_app, std::uint32_t page) {
    // EUserUGCList by the names the service takes; the lists it has no name for stay empty.
    constexpr std::array<const char*, 9> kLists = {"myfiles",         "", "", "", "", "myfavorites",
                                                   "mysubscriptions", "", ""};
    CPublishedFile_GetUserFiles_Request request;
    request.set_steamid(kIndividualAccount | account);
    request.set_type(list < kLists.size() ? kLists[list] : "");
    request.set_filetype(file_type(matching));
    request.set_creator_appid(creator_app);
    request.set_appid(consumer_app);
    request.set_page(page);
    set_default_returns(request);
    return created(self, request,
                   "CreateQueryUserUGCRequest(list " + std::to_string(list) + ", type " +
                       std::to_string(matching) + ", order " + std::to_string(order) + ", app " +
                       std::to_string(consumer_app) + ", page " + std::to_string(page) + ")");
}

// Steamworks' own argument order.
// NOLINTBEGIN(bugprone-easily-swappable-parameters)
CPublishedFile_QueryFiles_Request search(std::uint32_t type, std::uint32_t matching,
                                         std::uint32_t creator_app, std::uint32_t consumer_app) {
    // NOLINTEND(bugprone-easily-swappable-parameters)
    CPublishedFile_QueryFiles_Request request;
    request.set_query_type(query_type(type));
    request.set_filetype(file_type(matching));
    request.set_creator_appid(creator_app);
    request.set_appid(consumer_app);
    set_default_returns(request);
    return request;
}

std::uint64_t FUMAROLE_THISCALL create_all_query(Interface* self, std::uint32_t type,
                                                 std::uint32_t matching, std::uint32_t creator_app,
                                                 std::uint32_t consumer_app, std::uint32_t page) {
    CPublishedFile_QueryFiles_Request request = search(type, matching, creator_app, consumer_app);
    request.set_page(page);
    return created(self, request,
                   "CreateQueryAllUGCRequest(" + std::to_string(type) + ", type " +
                       std::to_string(matching) + ", app " + std::to_string(consumer_app) +
                       ", page " + std::to_string(page) + ")");
}

std::uint64_t FUMAROLE_THISCALL create_all_query_cursor(Interface* self, std::uint32_t type,
                                                        std::uint32_t matching,
                                                        std::uint32_t creator_app,
                                                        std::uint32_t consumer_app,
                                                        const char* cursor) {
    CPublishedFile_QueryFiles_Request request = search(type, matching, creator_app, consumer_app);
    request.set_cursor(cursor != nullptr ? cursor : "*");
    return created(self, request,
                   "CreateQueryAllUGCRequest(" + std::to_string(type) + ", type " +
                       std::to_string(matching) + ", app " + std::to_string(consumer_app) +
                       ", cursor)");
}

std::uint64_t FUMAROLE_THISCALL create_details_query(Interface* self, const std::uint64_t* items,
                                                     std::uint32_t count) {
    CPublishedFile_GetDetails_Request request;
    if (items != nullptr) {
        request.mutable_publishedfileids()->Assign(items, items + count);
    }
    request.set_includetags(true);
    request.set_includevotes(true);
    request.set_short_description(true);
    return created(self, request,
                   "CreateQueryUGCDetailsRequest(" + std::to_string(count) + " items)");
}

SteamAPICall FUMAROLE_THISCALL send_query(Interface* self, std::uint64_t query) {
    WorkshopQueries& queries = self->client->workshop_queries();
    const std::string what = "SendQueryUGCRequest(" + std::to_string(query) + ")";
    UgcQueryCompletedPayload failed{};
    failed.query = query;
    failed.result = cm::kResultFail;
    return worker_call(self, &Connection::published_files, kUgcQueryCompleted, failed, what,
                       [&queries, query, failed, what = what](workshop::PublishedFiles& files,
                                                              Connection& /*session*/) {
                           const std::optional<QueryRequest> request = queries.begin(query);
                           if (!request) {
                               return failed;
                           }
                           QueryAnswer answer = send(files, *request);
                           UgcQueryCompletedPayload payload{};
                           payload.query = query;
                           payload.result = cm::kResultOk;
                           payload.returned = static_cast<std::uint32_t>(answer.items.size());
                           payload.total = answer.total;
                           copy_text(answer.next_cursor, payload.next_cursor);
                           queries.finish(query, std::move(answer));
                           lucent::info("steamclient", "{} -> {} of {} items from Steam", what,
                                        payload.returned, payload.total);
                           return payload;
                       });
}

bool FUMAROLE_THISCALL release_query(Interface* self, std::uint64_t query) {
    return self->client->workshop_queries().release(query);
}

UgcDetailsOut details_out(const PublishedFileDetails& item) {
    UgcDetailsOut out{};
    out.item = item.publishedfileid();
    out.result = static_cast<std::int32_t>(item.result());
    out.file_type = static_cast<std::int32_t>(item.file_type());
    out.creator_app = item.creator_appid();
    out.consumer_app = item.consumer_appid();
    copy_text(item.title(), out.title);
    copy_text(description_of(item), out.description);
    out.owner = SteamId{item.creator()};
    out.created = item.time_created();
    out.updated = item.time_updated();
    out.added_to_list = item.time_subscribed();
    out.visibility = static_cast<std::int32_t>(item.visibility());
    out.banned = item.banned();
    out.accepted_for_use = item.workshop_accepted();
    out.tags_truncated = !copy_text(joined_tags(item), out.tags);
    out.file = item.hcontent_file();
    out.preview_file = item.hcontent_preview();
    copy_text(item.filename(), out.file_name);
    out.file_size = clamped_size(item.file_size());
    out.preview_file_size = clamped_size(item.preview_file_size());
    copy_text(item.url(), out.url);
    out.votes_up = item.vote_data().votes_up();
    out.votes_down = item.vote_data().votes_down();
    out.score = item.vote_data().score();
    out.children = item.num_children();
    out.total_size = item.file_size();
    return out;
}

// The number in "STEAMUGC_INTERFACE_VERSION020".
constexpr int kFirstTotalSizeVersion = 20;

// The bytes of SteamUGCDetails_t a game built for `version` has room for.
std::size_t details_size(int version) {
    if (version < 2) {
        return offsetof(UgcDetailsOut, children);
    }
    return version < kFirstTotalSizeVersion ? offsetof(UgcDetailsOut, total_size)
                                            : sizeof(UgcDetailsOut);
}

ItemPointer result_item(Interface* self, std::uint64_t query, std::uint32_t index) {
    return self->client->workshop_queries().item(query, index);
}

bool FUMAROLE_THISCALL query_result(Interface* self, std::uint64_t query, std::uint32_t index,
                                    UgcDetailsOut* out) {
    const ItemPointer item = result_item(self, query, index);
    if (item == nullptr || out == nullptr) {
        return false;
    }
    const UgcDetailsOut details = details_out(*item);
    std::memcpy(static_cast<void*>(out), &details, details_size(interface_version(*self->spec)));
    return true;
}

template <class Payload> SteamAPICall request_details(Interface* self, std::uint64_t item) {
    const std::string what = "RequestUGCDetails(" + std::to_string(item) + ")";
    const auto payload_of = [](const UgcDetailsOut& details) {
        Payload payload{};
        std::memcpy(static_cast<void*>(&payload.details), &details, sizeof payload.details);
        return payload;
    };
    UgcDetailsOut failed{};
    failed.item = item;
    failed.result = cm::kResultFail;
    return worker_call(
        self, &Connection::published_files, kUgcRequestDetailsResult, payload_of(failed), what,
        [item, what = what, payload_of, failed](workshop::PublishedFiles& files,
                                                Connection& /*session*/) {
            CPublishedFile_GetDetails_Request request;
            request.add_publishedfileids(item);
            request.set_includetags(true);
            request.set_includevotes(true);
            const auto found = files.details(request);
            lucent::info("steamclient", "{} -> {} items from Steam", what, found.size());
            return payload_of(found.empty() ? failed : details_out(found.front()));
        });
}

SteamAPICall FUMAROLE_THISCALL request_ugc_details(Interface* self, std::uint64_t item,
                                                   std::uint32_t /*max_age*/) {
    return interface_version(*self->spec) < kFirstTotalSizeVersion
               ? request_details<UgcRequestDetailsPayload>(self, item)
               : request_details<UgcRequestSizedDetailsPayload>(self, item);
}

SteamAPICall FUMAROLE_THISCALL request_current_details(Interface* self, std::uint64_t item) {
    return request_details<UgcRequestDetailsPayload>(self, item);
}

std::uint32_t FUMAROLE_THISCALL query_tag_count(Interface* self, std::uint64_t query,
                                                std::uint32_t index) {
    const ItemPointer item = result_item(self, query, index);
    return item != nullptr ? static_cast<std::uint32_t>(item->tags_size()) : 0;
}

bool tag_text(Interface* self, std::uint64_t query, std::uint32_t index, std::uint32_t tag,
              char* out, std::uint32_t size, bool shown) {
    const ItemPointer item = result_item(self, query, index);
    if (item == nullptr || tag >= static_cast<std::uint32_t>(item->tags_size())) {
        return false;
    }
    const PublishedFileDetails::Tag& found = item->tags(static_cast<int>(tag));
    return copy_text(shown && !found.display_name().empty() ? found.display_name() : found.tag(),
                     out, size);
}

bool FUMAROLE_THISCALL query_tag(Interface* self, std::uint64_t query, std::uint32_t index,
                                 std::uint32_t tag, char* out, std::uint32_t size) {
    return tag_text(self, query, index, tag, out, size, false);
}

bool FUMAROLE_THISCALL query_tag_display_name(Interface* self, std::uint64_t query,
                                              std::uint32_t index, std::uint32_t tag, char* out,
                                              std::uint32_t size) {
    return tag_text(self, query, index, tag, out, size, true);
}

bool FUMAROLE_THISCALL query_preview_url(Interface* self, std::uint64_t query, std::uint32_t index,
                                         char* out, std::uint32_t size) {
    const ItemPointer item = result_item(self, query, index);
    return item != nullptr && copy_text(item->preview_url(), out, size);
}

bool FUMAROLE_THISCALL query_metadata(Interface* self, std::uint64_t query, std::uint32_t index,
                                      char* out, std::uint32_t size) {
    const ItemPointer item = result_item(self, query, index);
    return item != nullptr && copy_text(item->metadata(), out, size);
}

bool FUMAROLE_THISCALL query_children(Interface* self, std::uint64_t query, std::uint32_t index,
                                      std::uint64_t* out, std::uint32_t max) {
    const ItemPointer item = result_item(self, query, index);
    if (item == nullptr || out == nullptr) {
        return false;
    }
    const auto count =
        std::min<std::uint32_t>(max, static_cast<std::uint32_t>(item->children_size()));
    for (std::uint32_t i = 0; i < count; ++i) {
        out[i] = item->children(static_cast<int>(i)).publishedfileid();
    }
    return true;
}

// EItemStatistic.
std::uint64_t statistic(const PublishedFileDetails& item, std::uint32_t which) {
    switch (which) {
    case 0:
        return item.subscriptions();
    case 1:
        return item.favorited();
    case 2:
        return item.followers();
    case 3:
        return item.lifetime_subscriptions();
    case 4:
        return item.lifetime_favorited();
    case 5:
        return item.lifetime_followers();
    case 6:
        return item.views();
    case 7:
        return item.num_reports();
    case 8:
        return item.lifetime_playtime();
    case 9:
        return item.lifetime_playtime_sessions();
    case 10:
        return item.num_comments_public();
    case 11:
        return item.playtime_stats().playtime_seconds();
    case 12:
        return item.playtime_stats().num_sessions();
    default:
        return 0;
    }
}

// The value is 32 bits wide before STEAMUGC_INTERFACE_VERSION009.
template <class Value>
bool FUMAROLE_THISCALL query_statistic(Interface* self, std::uint64_t query, std::uint32_t index,
                                       std::uint32_t which, Value* out) {
    const ItemPointer item = result_item(self, query, index);
    if (item == nullptr || out == nullptr) {
        return false;
    }
    *out = static_cast<Value>(statistic(*item, which));
    return true;
}

std::uint32_t FUMAROLE_THISCALL query_preview_count(Interface* self, std::uint64_t query,
                                                    std::uint32_t index) {
    const ItemPointer item = result_item(self, query, index);
    return item != nullptr ? static_cast<std::uint32_t>(item->previews_size()) : 0;
}

// EItemPreviewType of a picture.
constexpr std::uint32_t kPreviewImage = 0;

bool additional_preview(Interface* self, std::uint64_t query, std::uint32_t index,
                        std::uint32_t which, char* url, std::uint32_t url_size, char* name,
                        std::uint32_t name_size, std::uint32_t& type) {
    const ItemPointer item = result_item(self, query, index);
    if (item == nullptr || which >= static_cast<std::uint32_t>(item->previews_size())) {
        return false;
    }
    const PublishedFileDetails::Preview& preview = item->previews(static_cast<int>(which));
    type = preview.preview_type();
    copy_text(preview.filename(), name, name_size);
    return copy_text(preview.url().empty() ? preview.youtubevideoid() : preview.url(), url,
                     url_size);
}

bool FUMAROLE_THISCALL query_additional_preview(Interface* self, std::uint64_t query,
                                                std::uint32_t index, std::uint32_t which, char* url,
                                                std::uint32_t url_size, char* name,
                                                std::uint32_t name_size, std::uint32_t* type) {
    std::uint32_t found = 0;
    const bool copied =
        additional_preview(self, query, index, which, url, url_size, name, name_size, found);
    if (type != nullptr) {
        *type = found;
    }
    return copied;
}

// Before STEAMUGC_INTERFACE_VERSION008: whether it is a picture, and no file name.
bool FUMAROLE_THISCALL query_additional_preview_image(Interface* self, std::uint64_t query,
                                                      std::uint32_t index, std::uint32_t which,
                                                      char* url, std::uint32_t url_size,
                                                      bool* image) {
    std::uint32_t found = 0;
    const bool copied =
        additional_preview(self, query, index, which, url, url_size, nullptr, 0, found);
    if (image != nullptr) {
        *image = found == kPreviewImage;
    }
    return copied;
}

std::uint32_t FUMAROLE_THISCALL query_key_value_count(Interface* self, std::uint64_t query,
                                                      std::uint32_t index) {
    const ItemPointer item = result_item(self, query, index);
    return item != nullptr ? static_cast<std::uint32_t>(item->kvtags_size()) : 0;
}

bool FUMAROLE_THISCALL query_key_value(Interface* self, std::uint64_t query, std::uint32_t index,
                                       std::uint32_t which, char* key, std::uint32_t key_size,
                                       char* value, std::uint32_t value_size) {
    const ItemPointer item = result_item(self, query, index);
    if (item == nullptr || which >= static_cast<std::uint32_t>(item->kvtags_size())) {
        return false;
    }
    const PublishedFileDetails::KVTag& tag = item->kvtags(static_cast<int>(which));
    const bool key_whole = copy_text(tag.key(), key, key_size);
    return copy_text(tag.value(), value, value_size) && key_whole;
}

bool FUMAROLE_THISCALL query_first_key_value(Interface* self, std::uint64_t query,
                                             std::uint32_t index, const char* key, char* value,
                                             std::uint32_t value_size) {
    const ItemPointer item = result_item(self, query, index);
    if (item == nullptr || key == nullptr) {
        return false;
    }
    const auto found = std::ranges::find(item->kvtags(), std::string_view(key),
                                         [](const PublishedFileDetails::KVTag& tag) {
                                             return std::string_view(tag.key());
                                         });
    return found != item->kvtags().end() && copy_text(found->value(), value, value_size);
}

std::uint32_t FUMAROLE_THISCALL query_content_descriptors(Interface* self, std::uint64_t query,
                                                          std::uint32_t index, std::uint32_t* out,
                                                          std::uint32_t max) {
    const ItemPointer item = result_item(self, query, index);
    if (item == nullptr || out == nullptr) {
        return 0;
    }
    const auto count = std::min<std::uint32_t>(
        max, static_cast<std::uint32_t>(item->content_descriptorids_size()));
    for (std::uint32_t i = 0; i < count; ++i) {
        out[i] = static_cast<std::uint32_t>(item->content_descriptorids(static_cast<int>(i)));
    }
    return count;
}

// Applies `search` to a search, `user` to a user's list and `details` to named items; a request
// with no such setting takes it without effect, as Steam's does.
template <class Search, class User, class Details>
bool change(Interface* self, std::uint64_t query, Search search, User user, Details details) {
    struct Visitor {
        Search& search;
        User& user;
        Details& details;
        void operator()(CPublishedFile_QueryFiles_Request& request) const {
            search(request);
        }
        void operator()(CPublishedFile_GetUserFiles_Request& request) const {
            user(request);
        }
        void operator()(CPublishedFile_GetDetails_Request& request) const {
            details(request);
        }
    };
    return self->client->workshop_queries().change(query, [&](QueryRequest& request) {
        std::visit(Visitor{search, user, details}, request);
    });
}

constexpr auto kNoEffect = [](auto& /*request*/) {
};

// A setting searches and users' lists share.
template <class Listing>
bool change_listing(Interface* self, std::uint64_t query, Listing listing) {
    return change(self, query, listing, listing, kNoEffect);
}

std::string text_of(const char* text) {
    return text != nullptr ? text : "";
}

bool FUMAROLE_THISCALL add_required_tag(Interface* self, std::uint64_t query, const char* tag) {
    return change_listing(self, query, [tag](auto& request) {
        request.add_requiredtags(text_of(tag));
    });
}

bool FUMAROLE_THISCALL add_required_tag_group(Interface* self, std::uint64_t query,
                                              const StringArray* tags) {
    return tags != nullptr && change_listing(self, query, [tags](auto& request) {
               auto* group = request.add_taggroups();
               for (std::int32_t i = 0; i < tags->count; ++i) {
                   group->add_tags(text_of(tags->strings[i]));
               }
           });
}

bool FUMAROLE_THISCALL add_excluded_tag(Interface* self, std::uint64_t query, const char* tag) {
    return change_listing(self, query, [tag](auto& request) {
        request.add_excludedtags(text_of(tag));
    });
}

bool FUMAROLE_THISCALL add_required_key_value(Interface* self, std::uint64_t query, const char* key,
                                              const char* value) {
    return change_listing(self, query, [key, value](auto& request) {
        auto* tag = request.add_required_kv_tags();
        tag->set_key(text_of(key));
        tag->set_value(text_of(value));
    });
}

bool FUMAROLE_THISCALL return_only_ids(Interface* self, std::uint64_t query, bool on) {
    return change_listing(self, query, [on](auto& request) {
        request.set_ids_only(on);
    });
}

bool FUMAROLE_THISCALL return_total_only(Interface* self, std::uint64_t query, bool on) {
    return change_listing(self, query, [on](auto& request) {
        request.set_totalonly(on);
    });
}

bool FUMAROLE_THISCALL return_key_values(Interface* self, std::uint64_t query, bool on) {
    const auto listing = [on](auto& request) {
        request.set_return_kv_tags(on);
    };
    return change(self, query, listing, listing, [on](auto& request) {
        request.set_includekvtags(on);
    });
}

bool FUMAROLE_THISCALL return_long_description(Interface* self, std::uint64_t query, bool on) {
    const auto listing = [on](auto& request) {
        request.set_return_short_description(!on);
    };
    return change(self, query, listing, listing, [on](auto& request) {
        request.set_short_description(!on);
    });
}

bool FUMAROLE_THISCALL return_metadata(Interface* self, std::uint64_t query, bool on) {
    const auto listing = [on](auto& request) {
        request.set_return_metadata(on);
    };
    return change(self, query, listing, listing, [on](auto& request) {
        request.set_includemetadata(on);
    });
}

bool FUMAROLE_THISCALL return_children(Interface* self, std::uint64_t query, bool on) {
    const auto listing = [on](auto& request) {
        request.set_return_children(on);
    };
    return change(self, query, listing, listing, [on](auto& request) {
        request.set_includechildren(on);
    });
}

bool FUMAROLE_THISCALL return_previews(Interface* self, std::uint64_t query, bool on) {
    const auto listing = [on](auto& request) {
        request.set_return_previews(on);
    };
    return change(self, query, listing, listing, [on](auto& request) {
        request.set_includeadditionalpreviews(on);
    });
}

bool FUMAROLE_THISCALL return_playtime(Interface* self, std::uint64_t query, std::uint32_t days) {
    const auto each = [days](auto& request) {
        request.set_return_playtime_stats(days);
    };
    return change(self, query, each, each, each);
}

// Steam's ELanguage; fumarole's client is English, and other languages fall back to it.
bool FUMAROLE_THISCALL set_language(Interface* self, std::uint64_t query,
                                    const char* /*language*/) {
    return change(self, query, kNoEffect, kNoEffect, kNoEffect);
}

bool FUMAROLE_THISCALL allow_cached(Interface* self, std::uint64_t query, std::uint32_t max_age) {
    return change_listing(self, query, [max_age](auto& request) {
        request.set_cache_max_age_seconds(max_age);
    });
}

bool FUMAROLE_THISCALL match_cloud_file(Interface* self, std::uint64_t query, const char* name) {
    return change(
        self, query, kNoEffect,
        [name](auto& request) {
            request.set_match_cloud_filename(text_of(name));
        },
        kNoEffect);
}

bool FUMAROLE_THISCALL match_any_tag(Interface* self, std::uint64_t query, bool on) {
    return change(
        self, query,
        [on](auto& request) {
            request.set_match_all_tags(!on);
        },
        kNoEffect, kNoEffect);
}

bool FUMAROLE_THISCALL set_search_text(Interface* self, std::uint64_t query, const char* text) {
    return change(
        self, query,
        [text](auto& request) {
            request.set_search_text(text_of(text));
        },
        kNoEffect, kNoEffect);
}

bool FUMAROLE_THISCALL set_trend_days(Interface* self, std::uint64_t query, std::uint32_t days) {
    return change(
        self, query,
        [days](auto& request) {
            request.set_days(days);
        },
        kNoEffect, kNoEffect);
}

bool FUMAROLE_THISCALL set_created_range(Interface* self, std::uint64_t query, std::uint32_t start,
                                         std::uint32_t end) {
    return change_listing(self, query, [start, end](auto& request) {
        request.mutable_date_range_created()->set_timestamp_start(start);
        request.mutable_date_range_created()->set_timestamp_end(end);
    });
}

bool FUMAROLE_THISCALL set_updated_range(Interface* self, std::uint64_t query, std::uint32_t start,
                                         std::uint32_t end) {
    return change_listing(self, query, [start, end](auto& request) {
        request.mutable_date_range_updated()->set_timestamp_start(start);
        request.mutable_date_range_updated()->set_timestamp_end(end);
    });
}

std::uint32_t subscribed_count(Interface* self, bool disabled_too) {
    const auto count =
        static_cast<std::uint32_t>(self->client->workshop().subscribed(disabled_too).size());
    if (self->client->first_call("GetNumSubscribedItems " + std::to_string(count))) {
        lucent::info("steamclient", "GetNumSubscribedItems -> {}", count);
    }
    return count;
}

std::uint32_t subscribed_items(Interface* self, std::uint64_t* out, std::uint32_t max,
                               bool disabled_too) {
    if (out == nullptr) {
        return 0;
    }
    std::uint32_t count = 0;
    for (const workshop::StoredItem& item : self->client->workshop().subscribed(disabled_too)) {
        if (count == max) {
            break;
        }
        out[count++] = item.id;
    }
    return count;
}

std::uint32_t FUMAROLE_THISCALL num_subscribed(Interface* self) {
    return subscribed_count(self, false);
}

std::uint32_t FUMAROLE_THISCALL get_subscribed(Interface* self, std::uint64_t* out,
                                               std::uint32_t max) {
    return subscribed_items(self, out, max, false);
}

// STEAMUGC_INTERFACE_VERSION021 asks whether items disabled on this device count.
std::uint32_t FUMAROLE_THISCALL num_subscribed_disabled(Interface* self, bool disabled_too) {
    return subscribed_count(self, disabled_too);
}

std::uint32_t FUMAROLE_THISCALL get_subscribed_disabled(Interface* self, std::uint64_t* out,
                                                        std::uint32_t max, bool disabled_too) {
    return subscribed_items(self, out, max, disabled_too);
}

std::uint32_t FUMAROLE_THISCALL item_state(Interface* self, std::uint64_t item) {
    const std::uint32_t state = self->client->workshop().state(item);
    if (self->client->first_call("GetItemState " + std::to_string(item) + " " +
                                 std::to_string(state))) {
        lucent::info("steamclient", "GetItemState({}) -> {}", item, state);
    }
    return state;
}

// The installed item, with its size and place written out.
std::optional<workshop::StoredItem> install_info(Interface* self, std::uint64_t item,
                                                 std::uint64_t* size, char* folder,
                                                 std::uint32_t folder_size) {
    std::optional<workshop::StoredItem> found = self->client->workshop().find(item);
    if (!found || found->installed_content == 0) {
        return std::nullopt;
    }
    const std::string path = self->client->workshop().path(*found);
    if (!copy_text(path, folder, folder_size)) {
        return std::nullopt;
    }
    if (size != nullptr) {
        *size = found->size;
    }
    if (self->client->first_call("GetItemInstallInfo " + path)) {
        lucent::info("steamclient", "GetItemInstallInfo({}) -> {}", item, path);
    }
    return found;
}

bool FUMAROLE_THISCALL item_install_info(Interface* self, std::uint64_t item, std::uint64_t* size,
                                         char* folder, std::uint32_t folder_size,
                                         std::uint32_t* updated) {
    const auto found = install_info(self, item, size, folder, folder_size);
    if (found && updated != nullptr) {
        *updated = found->updated;
    }
    return found.has_value();
}

// STEAMUGC_INTERFACE_VERSION003: whether the item is a single file, in place of its time.
bool FUMAROLE_THISCALL item_install_info_legacy(Interface* self, std::uint64_t item,
                                                std::uint64_t* size, char* folder,
                                                std::uint32_t folder_size, bool* single_file) {
    const auto found = install_info(self, item, size, folder, folder_size);
    if (found && single_file != nullptr) {
        *single_file = found->single_file;
    }
    return found.has_value();
}

bool FUMAROLE_THISCALL item_install_info_plain(Interface* self, std::uint64_t item,
                                               std::uint64_t* size, char* folder,
                                               std::uint32_t folder_size) {
    return install_info(self, item, size, folder, folder_size).has_value();
}

bool FUMAROLE_THISCALL item_download_info(Interface* self, std::uint64_t item, std::uint64_t* done,
                                          std::uint64_t* total) {
    const std::optional<DownloadedBytes> now = self->client->workshop().downloading(item);
    if (now && done != nullptr) {
        *done = now->done;
    }
    if (now && total != nullptr) {
        *total = now->total;
    }
    return now.has_value();
}

bool FUMAROLE_THISCALL item_update_info(Interface* self, std::uint64_t item, bool* needs_update,
                                        bool* downloading, std::uint64_t* done,
                                        std::uint64_t* total) {
    const std::optional<workshop::StoredItem> found = self->client->workshop().find(item);
    if (!found) {
        return false;
    }
    const workshop::ItemState state = found->state();
    if (needs_update != nullptr) {
        *needs_update =
            state == workshop::ItemState::Missing || state == workshop::ItemState::Outdated;
    }
    const bool active = item_download_info(self, item, done, total);
    if (downloading != nullptr) {
        *downloading = active;
    }
    return true;
}

bool FUMAROLE_THISCALL download_item(Interface* self, std::uint64_t item, bool high_priority) {
    lucent::info("steamclient", "DownloadItem({}, high priority {})", item, high_priority);
    if (item == 0 || !self->client->connection().signed_in()) {
        return false;
    }
    self->client->workshop().download(item);
    return true;
}

void FUMAROLE_THISCALL suspend_downloads(Interface* /*self*/, bool /*suspend*/) {
}

SteamAPICall FUMAROLE_THISCALL set_item_vote(Interface* self, std::uint64_t item, bool up) {
    const std::string what = "SetUserItemVote(" + std::to_string(item) + ")";
    return worker_call(
        self, &Connection::published_files, kUgcSetUserItemVoteResult,
        UgcSetUserItemVotePayload{item, cm::kResultFail, up}, what,
        [item, up, what = what](workshop::PublishedFiles& files, Connection& /*session*/) {
            const int result = files.vote(item, up);
            lucent::info("steamclient", "{} -> EResult {} from Steam", what, result);
            return UgcSetUserItemVotePayload{item, result, up};
        });
}

SteamAPICall FUMAROLE_THISCALL get_item_vote(Interface* self, std::uint64_t item) {
    return worker_call(self, &Connection::published_files, kUgcGetUserItemVoteResult,
                       UgcGetUserItemVotePayload{item, cm::kResultFail, false, false, false},
                       "GetUserItemVote(" + std::to_string(item) + ")",
                       [item](workshop::PublishedFiles& files, Connection& /*session*/) {
                           const auto vote = files.own_vote(item);
                           return UgcGetUserItemVotePayload{item, cm::kResultOk, vote.vote_for(),
                                                            vote.vote_against(), vote.vote_later()};
                       });
}

} // namespace

std::vector<ServedMethod> ugc_methods(const InterfaceSpec& spec) {
    const int version = interface_version(spec);
    return {
        serve("CreateQueryUserUGCRequest", &create_user_query),
        serve("CreateQueryAllUGCRequest", &create_all_query),
        serve("CreateQueryAllUGCRequestPage", &create_all_query),
        serve("CreateQueryAllUGCRequestCursor", &create_all_query_cursor),
        serve("CreateQueryUGCDetailsRequest", &create_details_query),
        serve("SendQueryUGCRequest", &send_query),
        serve("GetQueryUGCResult", &query_result),
        serve("GetQueryUGCNumTags", &query_tag_count),
        serve("GetQueryUGCTag", &query_tag),
        serve("GetQueryUGCTagDisplayName", &query_tag_display_name),
        serve("GetQueryUGCPreviewURL", &query_preview_url),
        serve("GetQueryUGCMetadata", &query_metadata),
        serve("GetQueryUGCChildren", &query_children),
        version < 9 ? serve("GetQueryUGCStatistic", &query_statistic<std::uint32_t>)
                    : serve("GetQueryUGCStatistic", &query_statistic<std::uint64_t>),
        serve("GetQueryUGCNumAdditionalPreviews", &query_preview_count),
        version < 8 ? serve("GetQueryUGCAdditionalPreview", &query_additional_preview_image)
                    : serve("GetQueryUGCAdditionalPreview", &query_additional_preview),
        serve("GetQueryUGCNumKeyValueTags", &query_key_value_count),
        serve("GetQueryUGCKeyValueTag", &query_key_value),
        serve("GetQueryFirstUGCKeyValueTag", &query_first_key_value),
        serve("GetQueryUGCContentDescriptors", &query_content_descriptors),
        serve("ReleaseQueryUGCRequest", &release_query),
        serve("AddRequiredTag", &add_required_tag),
        serve("AddRequiredTagGroup", &add_required_tag_group),
        serve("AddExcludedTag", &add_excluded_tag),
        serve("AddRequiredKeyValueTag", &add_required_key_value),
        serve("SetReturnOnlyIDs", &return_only_ids),
        serve("SetReturnTotalOnly", &return_total_only),
        serve("SetReturnKeyValueTags", &return_key_values),
        serve("SetReturnLongDescription", &return_long_description),
        serve("SetReturnMetadata", &return_metadata),
        serve("SetReturnChildren", &return_children),
        serve("SetReturnAdditionalPreviews", &return_previews),
        serve("SetReturnPlaytimeStats", &return_playtime),
        serve("SetLanguage", &set_language),
        serve("SetAllowCachedResponse", &allow_cached),
        serve("SetCloudFileNameFilter", &match_cloud_file),
        serve("SetMatchAnyTag", &match_any_tag),
        serve("SetSearchText", &set_search_text),
        serve("SetRankedByTrendDays", &set_trend_days),
        serve("SetTimeCreatedDateRange", &set_created_range),
        serve("SetTimeUpdatedDateRange", &set_updated_range),
        version < 2 ? serve("RequestUGCDetails", &request_current_details)
                    : serve("RequestUGCDetails", &request_ugc_details),
        serve("SubscribeItem", &subscribe_item),
        serve("UnsubscribeItem", &unsubscribe_item),
        version < 21 ? serve("GetNumSubscribedItems", &num_subscribed)
                     : serve("GetNumSubscribedItems", &num_subscribed_disabled),
        version < 21 ? serve("GetSubscribedItems", &get_subscribed)
                     : serve("GetSubscribedItems", &get_subscribed_disabled),
        serve("GetItemState", &item_state),
        version < 3   ? serve("GetItemInstallInfo", &item_install_info_plain)
        : version < 4 ? serve("GetItemInstallInfo", &item_install_info_legacy)
                      : serve("GetItemInstallInfo", &item_install_info),
        serve("GetItemUpdateInfo", &item_update_info),
        serve("GetItemDownloadInfo", &item_download_info),
        serve("DownloadItem", &download_item),
        serve("SuspendDownloads", &suspend_downloads),
        serve("SetUserItemVote", &set_item_vote),
        serve("GetUserItemVote", &get_item_vote),
    };
}

} // namespace fumarole::steamclient
