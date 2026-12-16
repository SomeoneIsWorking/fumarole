#include "stats/leaderboards.h"

#include "cm/emsg.h"

#include <steammessages_clientserver_lbs.pb.h>

#include <chrono>
#include <cstring>

namespace fumarole::stats {

namespace {

constexpr auto kLeaderboardTimeout = std::chrono::seconds(30);

std::vector<std::int32_t> details_of(const std::string& bytes) {
    std::vector<std::int32_t> details(bytes.size() / sizeof(std::int32_t));
    std::memcpy(details.data(), bytes.data(), details.size() * sizeof(std::int32_t));
    return details;
}

} // namespace

Leaderboards::Leaderboards(cm::Client& client, std::uint32_t app_id)
    : client_(client), app_id_(app_id) {
}

FoundLeaderboard Leaderboards::find(std::string_view name, std::int32_t sort_method,
                                    std::int32_t display_type, bool create_if_not_found) {
    CMsgClientLBSFindOrCreateLB request;
    request.set_app_id(app_id_);
    request.set_leaderboard_sort_method(sort_method);
    request.set_leaderboard_display_type(display_type);
    request.set_create_if_not_found(create_if_not_found);
    request.set_leaderboard_name(std::string(name));
    auto response =
        client_
            .call_for_app(cm::EMsg::ClientLBSFindOrCreateLB, app_id_, request, kLeaderboardTimeout)
            .parse<CMsgClientLBSFindOrCreateLBResponse>();
    FoundLeaderboard found{response.eresult(), std::nullopt};
    if (response.eresult() != cm::kResultOk || response.leaderboard_id() == 0) {
        return found;
    }
    Leaderboard leaderboard{response.leaderboard_id(),
                            response.has_leaderboard_name() ? response.leaderboard_name()
                                                            : std::string(name),
                            response.leaderboard_entry_count(), response.leaderboard_sort_method(),
                            response.leaderboard_display_type()};
    std::lock_guard lock(mutex_);
    known_[leaderboard.id] = leaderboard;
    found.leaderboard = std::move(leaderboard);
    return found;
}

std::optional<Leaderboard> Leaderboards::known(std::int32_t id) {
    std::lock_guard lock(mutex_);
    auto found = known_.find(id);
    if (found == known_.end()) {
        return std::nullopt;
    }
    return found->second;
}

DownloadedEntries Leaderboards::download(std::int32_t id, const EntriesRequest& entries_request) {
    CMsgClientLBSGetLBEntries request;
    request.set_app_id(static_cast<std::int32_t>(app_id_));
    request.set_leaderboard_id(id);
    request.set_range_start(entries_request.range_start);
    request.set_range_end(entries_request.range_end);
    request.set_leaderboard_data_request(entries_request.request);
    for (std::uint64_t steam_id : entries_request.steam_ids) {
        request.add_steamids(steam_id);
    }
    auto response =
        client_.call_for_app(cm::EMsg::ClientLBSGetLBEntries, app_id_, request, kLeaderboardTimeout)
            .parse<CMsgClientLBSGetLBEntriesResponse>();
    DownloadedEntries result{response.eresult(), 0, 0, {}};
    if (response.eresult() != cm::kResultOk) {
        return result;
    }
    std::vector<LeaderboardEntry> entries;
    entries.reserve(static_cast<std::size_t>(response.entries_size()));
    for (const auto& entry : response.entries()) {
        result.users.push_back(entry.steam_id_user());
        entries.push_back({entry.steam_id_user(), entry.global_rank(), entry.score(),
                           details_of(entry.details()), entry.ugc_id()});
    }
    std::lock_guard lock(mutex_);
    if (auto board = known_.find(id); board != known_.end()) {
        board->second.entry_count = response.leaderboard_entry_count();
    }
    result.handle = next_download_++;
    result.count = entries.size();
    downloads_[result.handle] = std::move(entries);
    return result;
}

std::optional<LeaderboardEntry> Leaderboards::downloaded(std::uint64_t handle, std::size_t index) {
    std::lock_guard lock(mutex_);
    auto found = downloads_.find(handle);
    if (found == downloads_.end() || index >= found->second.size()) {
        return std::nullopt;
    }
    return found->second[index];
}

UploadedScore Leaderboards::upload(std::int32_t id, const ScoreUpload& upload) {
    CMsgClientLBSSetScore request;
    request.set_app_id(app_id_);
    request.set_leaderboard_id(id);
    request.set_score(upload.score);
    request.set_details(std::string(reinterpret_cast<const char*>(upload.details.data()),
                                    upload.details.size() * sizeof(std::int32_t)));
    request.set_upload_score_method(upload.method);
    auto response =
        client_.call_for_app(cm::EMsg::ClientLBSSetScore, app_id_, request, kLeaderboardTimeout)
            .parse<CMsgClientLBSSetScoreResponse>();
    if (response.eresult() == cm::kResultOk) {
        std::lock_guard lock(mutex_);
        if (auto board = known_.find(id); board != known_.end()) {
            board->second.entry_count = response.leaderboard_entry_count();
        }
    }
    return {response.eresult(), response.score_changed(), response.global_rank_new(),
            response.global_rank_previous()};
}

int Leaderboards::attach_ugc(std::int32_t id, std::uint64_t ugc) {
    CMsgClientLBSSetUGC request;
    request.set_app_id(app_id_);
    request.set_leaderboard_id(id);
    request.set_ugc_id(ugc);
    return client_.call_for_app(cm::EMsg::ClientLBSSetUGC, app_id_, request, kLeaderboardTimeout)
        .parse<CMsgClientLBSSetUGCResponse>()
        .eresult();
}

} // namespace fumarole::stats
