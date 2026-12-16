#include "steamclient/client.h"
#include "steamclient/served.h"

#include <lucent/log.h>

#include <algorithm>
#include <span>
#include <string>
#include <utility>
#include <vector>

// ISteamUserStats leaderboards: Steam's leaderboard service through stats::Leaderboards, each
// request on the session's worker completing its API call.
namespace fumarole::steamclient {

namespace {

// SteamLeaderboard_t is Steam's leaderboard id.
std::int32_t board_id(std::uint64_t leaderboard) {
    return static_cast<std::int32_t>(leaderboard);
}

// Runs `request` on the worker with the leaderboards and the session, and completes `call` with
// what it returns, or with `failed` when not signed in or the request throws.
template <class Payload, class Request>
SteamAPICall leaderboard_call(Interface* self, int callback, Payload failed, std::string what,
                              Request request) {
    Connection& connection = self->client->connection();
    Callbacks& callbacks = self->client->callbacks();
    SteamAPICall call = callbacks.start_call();
    connection.run_on_worker([&connection, &callbacks, call, callback, failed,
                              what = std::move(what), request = std::move(request)] {
        Payload payload = failed;
        try {
            if (stats::Leaderboards* boards = connection.leaderboards()) {
                payload = request(*boards, connection);
            } else {
                lucent::warn("steamclient", "{}: not signed in", what);
            }
        } catch (const std::exception& failure) {
            lucent::error("steamclient", "{} failed: {}", what, failure.what());
        }
        callbacks.complete_call(call, callback, payload);
    });
    return call;
}

SteamAPICall find(Interface* self, std::string name, std::int32_t sort_method,
                  std::int32_t display_type, bool create) {
    std::string what = (create ? "FindOrCreateLeaderboard(" : "FindLeaderboard(") + name + ")";
    return leaderboard_call(
        self, kLeaderboardFindResult, LeaderboardFindResultPayload{0, 0}, what,
        [name = std::move(name), sort_method, display_type, create,
         what](stats::Leaderboards& boards, Connection& /*session*/) {
            stats::FoundLeaderboard found = boards.find(name, sort_method, display_type, create);
            lucent::info("steamclient", "{} -> EResult {} from Steam, id {}, {} entries", what,
                         found.eresult, found.leaderboard ? found.leaderboard->id : 0,
                         found.leaderboard ? found.leaderboard->entry_count : 0);
            if (!found.leaderboard) {
                return LeaderboardFindResultPayload{0, 0};
            }
            return LeaderboardFindResultPayload{
                static_cast<std::uint64_t>(static_cast<std::uint32_t>(found.leaderboard->id)), 1};
        });
}

SteamAPICall FUMAROLE_THISCALL find_or_create_leaderboard(Interface* self, const char* name,
                                                          std::int32_t sort_method,
                                                          std::int32_t display_type) {
    return find(self, name != nullptr ? name : "", sort_method, display_type, true);
}

SteamAPICall FUMAROLE_THISCALL find_leaderboard(Interface* self, const char* name) {
    return find(self, name != nullptr ? name : "", 0, 0, false);
}

std::optional<stats::Leaderboard> known_board(Interface* self, std::uint64_t leaderboard) {
    stats::Leaderboards* boards = self->client->connection().leaderboards();
    return boards != nullptr ? boards->known(board_id(leaderboard)) : std::nullopt;
}

const char* FUMAROLE_THISCALL leaderboard_name(Interface* self, std::uint64_t leaderboard) {
    std::optional<stats::Leaderboard> board = known_board(self, leaderboard);
    return board ? self->client->kept(board->name) : "";
}

std::int32_t FUMAROLE_THISCALL leaderboard_entry_count(Interface* self, std::uint64_t leaderboard) {
    std::optional<stats::Leaderboard> board = known_board(self, leaderboard);
    return board ? board->entry_count : 0;
}

std::int32_t FUMAROLE_THISCALL leaderboard_sort_method(Interface* self, std::uint64_t leaderboard) {
    std::optional<stats::Leaderboard> board = known_board(self, leaderboard);
    return board ? board->sort_method : 0;
}

std::int32_t FUMAROLE_THISCALL leaderboard_display_type(Interface* self,
                                                        std::uint64_t leaderboard) {
    std::optional<stats::Leaderboard> board = known_board(self, leaderboard);
    return board ? board->display_type : 0;
}

SteamAPICall download(Interface* self, std::uint64_t leaderboard, stats::EntriesRequest request) {
    std::string what = "DownloadLeaderboardEntries(" + std::to_string(board_id(leaderboard)) +
                       ", request " + std::to_string(request.request) + ", " +
                       std::to_string(request.range_start) + ".." +
                       std::to_string(request.range_end) + ", " +
                       std::to_string(request.steam_ids.size()) + " users)";
    return leaderboard_call(
        self, kLeaderboardScoresDownloaded, LeaderboardScoresDownloadedPayload{leaderboard, 0, 0},
        what,
        [leaderboard, request = std::move(request), what](stats::Leaderboards& boards,
                                                          Connection& session) {
            stats::DownloadedEntries downloaded = boards.download(board_id(leaderboard), request);
            // Steam's client fetches the entries' names so the game can show them.
            account::Personas* personas = session.personas();
            std::size_t asked = personas != nullptr ? personas->request(downloaded.users) : 0;
            lucent::info("steamclient", "{} -> EResult {} from Steam, {} entries, {} names asked",
                         what, downloaded.eresult, downloaded.count, asked);
            return LeaderboardScoresDownloadedPayload{leaderboard, downloaded.handle,
                                                      static_cast<std::int32_t>(downloaded.count)};
        });
}

SteamAPICall FUMAROLE_THISCALL download_leaderboard_entries(Interface* self,
                                                            std::uint64_t leaderboard,
                                                            std::int32_t request,
                                                            std::int32_t start, std::int32_t end) {
    return download(self, leaderboard, stats::EntriesRequest{request, start, end, {}});
}

// k_ELeaderboardDataRequestUsers.
constexpr std::int32_t kRequestUsers = 3;

SteamAPICall FUMAROLE_THISCALL download_leaderboard_entries_for_users(Interface* self,
                                                                      std::uint64_t leaderboard,
                                                                      const SteamId* users,
                                                                      std::int32_t count) {
    std::vector<std::uint64_t> ids;
    if (users != nullptr && count > 0) {
        for (const SteamId& user : std::span(users, static_cast<std::size_t>(count))) {
            ids.push_back(user.value);
        }
    }
    return download(self, leaderboard, stats::EntriesRequest{kRequestUsers, 0, 0, std::move(ids)});
}

bool FUMAROLE_THISCALL downloaded_leaderboard_entry(Interface* self, std::uint64_t entries,
                                                    std::int32_t index, LeaderboardEntryOut* out,
                                                    std::int32_t* details,
                                                    std::int32_t details_max) {
    stats::Leaderboards* boards = self->client->connection().leaderboards();
    std::optional<stats::LeaderboardEntry> entry =
        boards != nullptr && index >= 0
            ? boards->downloaded(entries, static_cast<std::size_t>(index))
            : std::nullopt;
    if (!entry || out == nullptr) {
        return false;
    }
    std::size_t copied = 0;
    if (details != nullptr && details_max > 0) {
        copied = std::min(entry->details.size(), static_cast<std::size_t>(details_max));
        std::copy_n(entry->details.begin(), copied, details);
    }
    *out = LeaderboardEntryOut{SteamId{entry->steam_id}, entry->global_rank, entry->score,
                               static_cast<std::int32_t>(entry->details.size()), entry->ugc};
    return true;
}

SteamAPICall FUMAROLE_THISCALL upload_leaderboard_score(Interface* self, std::uint64_t leaderboard,
                                                        std::int32_t method, std::int32_t score,
                                                        const std::int32_t* details,
                                                        std::int32_t count) {
    stats::ScoreUpload upload{method, score, {}};
    if (details != nullptr && count > 0) {
        upload.details.assign(details, details + count);
    }
    std::string what = "UploadLeaderboardScore(" + std::to_string(board_id(leaderboard)) + ", " +
                       std::to_string(score) + ")";
    return leaderboard_call(
        self, kLeaderboardScoreUploaded,
        LeaderboardScoreUploadedPayload{0, leaderboard, score, 0, 0, 0}, what,
        [leaderboard, score, upload = std::move(upload), what](stats::Leaderboards& boards,
                                                               Connection& /*session*/) {
            stats::UploadedScore uploaded = boards.upload(board_id(leaderboard), upload);
            lucent::info("steamclient", "{} -> EResult {} from Steam, rank {} (was {})", what,
                         uploaded.eresult, uploaded.global_rank_new, uploaded.global_rank_previous);
            return LeaderboardScoreUploadedPayload{
                static_cast<std::uint8_t>(uploaded.eresult == cm::kResultOk),
                leaderboard,
                score,
                static_cast<std::uint8_t>(uploaded.score_changed),
                uploaded.global_rank_new,
                uploaded.global_rank_previous};
        });
}

SteamAPICall FUMAROLE_THISCALL attach_leaderboard_ugc(Interface* self, std::uint64_t leaderboard,
                                                      std::uint64_t ugc) {
    std::string what = "AttachLeaderboardUGC(" + std::to_string(board_id(leaderboard)) + ")";
    return leaderboard_call(
        self, kLeaderboardUgcSet, LeaderboardUgcSetPayload{cm::kResultFail, leaderboard}, what,
        [leaderboard, ugc, what](stats::Leaderboards& boards, Connection& /*session*/) {
            int eresult = boards.attach_ugc(board_id(leaderboard), ugc);
            lucent::info("steamclient", "{} -> EResult {} from Steam", what, eresult);
            return LeaderboardUgcSetPayload{eresult, leaderboard};
        });
}

} // namespace

std::vector<ServedMethod> leaderboard_methods() {
    return {
        serve("FindOrCreateLeaderboard", &find_or_create_leaderboard),
        serve("FindLeaderboard", &find_leaderboard),
        serve("GetLeaderboardName", &leaderboard_name),
        serve("GetLeaderboardEntryCount", &leaderboard_entry_count),
        serve("GetLeaderboardSortMethod", &leaderboard_sort_method),
        serve("GetLeaderboardDisplayType", &leaderboard_display_type),
        serve("DownloadLeaderboardEntries", &download_leaderboard_entries),
        serve("DownloadLeaderboardEntriesForUsers", &download_leaderboard_entries_for_users),
        serve("GetDownloadedLeaderboardEntry", &downloaded_leaderboard_entry),
        serve("UploadLeaderboardScore", &upload_leaderboard_score),
        serve("AttachLeaderboardUGC", &attach_leaderboard_ugc),
    };
}

} // namespace fumarole::steamclient
