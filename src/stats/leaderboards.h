#pragma once

#include "cm/client.h"

#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fumarole::stats {

// ELeaderboardSortMethod, ELeaderboardDisplayType, ELeaderboardDataRequest and
// ELeaderboardUploadScoreMethod travel as the SDK's integers.
struct Leaderboard {
    std::int32_t id = 0;
    std::string name;
    std::int32_t entry_count = 0;
    std::int32_t sort_method = 0;
    std::int32_t display_type = 0;
};

struct FoundLeaderboard {
    int eresult = 0;
    std::optional<Leaderboard> leaderboard;
};

struct LeaderboardEntry {
    std::uint64_t steam_id = 0;
    std::int32_t global_rank = 0;
    std::int32_t score = 0;
    std::vector<std::int32_t> details;
    std::uint64_t ugc = 0;
};

// ELeaderboardDataRequest with its range; `steam_ids` only for the "users" request.
struct EntriesRequest {
    std::int32_t request = 0;
    std::int32_t range_start = 0;
    std::int32_t range_end = 0;
    std::vector<std::uint64_t> steam_ids;
};

struct ScoreUpload {
    std::int32_t method = 0;
    std::int32_t score = 0;
    std::vector<std::int32_t> details;
};

struct DownloadedEntries {
    int eresult = 0;
    std::uint64_t handle = 0;
    std::size_t count = 0;
    std::vector<std::uint64_t> users;
};

struct UploadedScore {
    int eresult = 0;
    bool score_changed = false;
    std::int32_t global_rank_new = 0;
    std::int32_t global_rank_previous = 0;
};

// The running app's leaderboards on Steam's leaderboard service (ClientLBS* messages): found or
// created by name, their entries downloaded into numbered sets the game reads back, scores and
// UGC attached. Safe to use from any thread.
class Leaderboards {
  public:
    Leaderboards(cm::Client& client, std::uint32_t app_id);

    // A found leaderboard is remembered for the accessors below.
    FoundLeaderboard find(std::string_view name, std::int32_t sort_method,
                          std::int32_t display_type, bool create_if_not_found);
    std::optional<Leaderboard> known(std::int32_t id);

    // The entries stay readable by the returned handle.
    DownloadedEntries download(std::int32_t id, const EntriesRequest& request);
    std::optional<LeaderboardEntry> downloaded(std::uint64_t handle, std::size_t index);

    UploadedScore upload(std::int32_t id, const ScoreUpload& upload);
    int attach_ugc(std::int32_t id, std::uint64_t ugc);

  private:
    cm::Client& client_;
    std::uint32_t app_id_;
    std::mutex mutex_;
    std::map<std::int32_t, Leaderboard> known_;
    std::map<std::uint64_t, std::vector<LeaderboardEntry>> downloads_;
    std::uint64_t next_download_ = 1;
};

} // namespace fumarole::stats
