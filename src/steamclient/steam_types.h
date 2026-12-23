#pragma once

#include <cstddef>
#include <cstdint>

// Steamworks ABI types, written from the public API reference (partner.steamgames.com/doc/api).
namespace fumarole::steamclient {

using HSteamPipe = std::int32_t;
using HSteamUser = std::int32_t;
using HAuthTicket = std::uint32_t;
using SteamAPICall = std::uint64_t;
using AppId = std::uint32_t;

inline constexpr SteamAPICall kInvalidApiCall = 0;
inline constexpr HAuthTicket kInvalidAuthTicket = 0;
inline constexpr std::uint32_t kUniversePublic = 1;

// A struct a method returns through MSVC's hidden return pointer.
template <class T> struct Returned {
    T value;
};

struct SteamId {
    std::uint64_t value;
};

// CallbackMsg_t, filled by Steam_BGetCallback; same offsets under either packing.
struct CallbackMsg {
    HSteamUser user;
    std::int32_t callback;
    std::uint8_t* param;
    std::int32_t param_size;
};

#ifndef _WIN32
#pragma pack(push, 4)
#endif

// Callback ids and payloads (k_iSteamUserCallbacks = 100, k_iSteamFriendsCallbacks = 300,
// k_iSteamUtilsCallbacks = 700,
// k_iSteamUserStatsCallbacks = 1100, k_iClientRemoteStorageCallbacks = 1300,
// k_iSteamInventoryCallbacks = 4700). Payloads use the SDK's packing: 8 bytes on Windows,
// which is natural alignment for these fields, and 4 on macOS and Linux
// (VALVE_CALLBACK_PACK_SMALL), where a 64-bit field may sit at an offset of 4 modulo 8.
inline constexpr int kSteamServersConnected = 101;
inline constexpr int kSteamServerConnectFailure = 102;
inline constexpr int kEncryptedAppTicketResponse = 154;
inline constexpr int kGetAuthSessionTicketResponse = 163;
inline constexpr int kPersonaStateChange = 304;
inline constexpr int kSteamApiCallCompleted = 703;
inline constexpr int kUserStatsReceived = 1101;
inline constexpr int kUserStatsStored = 1102;
inline constexpr int kUserAchievementStored = 1103;
inline constexpr int kLeaderboardFindResult = 1104;
inline constexpr int kLeaderboardScoresDownloaded = 1105;
inline constexpr int kLeaderboardScoreUploaded = 1106;
inline constexpr int kLeaderboardUgcSet = 1111;
inline constexpr int kRemoteStorageEnumerateUserPublishedFiles = 1312;
inline constexpr int kRemoteStorageSubscribePublishedFile = 1313;
inline constexpr int kRemoteStorageEnumerateUserSubscribedFiles = 1314;
inline constexpr int kRemoteStorageUnsubscribePublishedFile = 1315;
inline constexpr int kRemoteStorageDownloadUgc = 1317;
inline constexpr int kRemoteStorageGetPublishedFileDetails = 1318;
inline constexpr int kRemoteStorageEnumerateWorkshopFiles = 1319;
inline constexpr int kRemoteStorageGetPublishedItemVoteDetails = 1320;
inline constexpr int kRemoteStoragePublishedFileSubscribed = 1321;
inline constexpr int kRemoteStoragePublishedFileUnsubscribed = 1322;
inline constexpr int kRemoteStorageUserVoteDetails = 1325;
inline constexpr int kRemoteStorageFileWriteAsyncComplete = 1331;
inline constexpr int kRemoteStorageFileReadAsyncComplete = 1332;
inline constexpr int kUgcQueryCompleted = 3401;
inline constexpr int kUgcRequestDetailsResult = 3402;
inline constexpr int kUgcItemInstalled = 3405;
inline constexpr int kUgcDownloadItemResult = 3406;
inline constexpr int kUgcSetUserItemVoteResult = 3408;
inline constexpr int kUgcGetUserItemVoteResult = 3409;
inline constexpr int kSteamInventoryDefinitionUpdate = 4702;

inline constexpr std::size_t kAchievementNameSize = 128;

struct SteamServerConnectFailurePayload {
    std::int32_t result;
    bool still_retrying;
};

struct EncryptedAppTicketResponsePayload {
    std::int32_t result;
};

struct GetAuthSessionTicketResponsePayload {
    HAuthTicket ticket;
    std::int32_t result;
};

struct UserStatsReceivedPayload {
    std::uint64_t game_id;
    std::int32_t result;
    SteamId user;
};

struct UserStatsStoredPayload {
    std::uint64_t game_id;
    std::int32_t result;
};

struct UserAchievementStoredPayload {
    std::uint64_t game_id;
    bool group_achievement;
    char name[kAchievementNameSize];
    std::uint32_t current_progress;
    std::uint32_t max_progress;
};

// FriendGameInfo_t, filled by GetFriendGamePlayed.
struct FriendGameInfo {
    std::uint64_t game_id;
    std::uint32_t game_ip;
    std::uint16_t game_port;
    std::uint16_t query_port;
    SteamId lobby;
};

struct PersonaStateChangePayload {
    std::uint64_t steam_id;
    std::int32_t change_flags;
};

struct LeaderboardFindResultPayload {
    std::uint64_t leaderboard;
    std::uint8_t found;
};

struct LeaderboardScoresDownloadedPayload {
    std::uint64_t leaderboard;
    std::uint64_t entries;
    std::int32_t count;
};

struct LeaderboardScoreUploadedPayload {
    std::uint8_t success;
    std::uint64_t leaderboard;
    std::int32_t score;
    std::uint8_t score_changed;
    std::int32_t global_rank_new;
    std::int32_t global_rank_previous;
};

struct LeaderboardUgcSetPayload {
    std::int32_t result;
    std::uint64_t leaderboard;
};

// LeaderboardEntry_t, filled by GetDownloadedLeaderboardEntry.
struct LeaderboardEntryOut {
    SteamId user;
    std::int32_t global_rank;
    std::int32_t score;
    std::int32_t details;
    std::uint64_t ugc;
};

struct RemoteStorageFileWriteAsyncCompletePayload {
    std::int32_t result;
};

struct RemoteStorageFileReadAsyncCompletePayload {
    SteamAPICall call;
    std::int32_t result;
    std::uint32_t offset;
    std::uint32_t read;
};

// A Workshop item (UGC) or uploaded file, by result: the shape several Workshop answers share.
struct PublishedFileResultPayload {
    std::int32_t result;
    std::uint64_t item;
};

struct PublishedFileChangedPayload {
    std::uint64_t item;
    AppId app;
};

// Items an enumeration call returns at most.
inline constexpr std::size_t kEnumeratedFiles = 50;

struct EnumerateUserPublishedFilesPayload {
    std::int32_t result;
    std::int32_t returned;
    std::int32_t total;
    std::uint64_t items[kEnumeratedFiles];
};

struct EnumerateUserSubscribedFilesPayload {
    std::int32_t result;
    std::int32_t returned;
    std::int32_t total;
    std::uint64_t items[kEnumeratedFiles];
    std::uint32_t subscribed[kEnumeratedFiles];
};

struct EnumerateWorkshopFilesPayload {
    std::int32_t result;
    std::int32_t returned;
    std::int32_t total;
    std::uint64_t items[kEnumeratedFiles];
    float scores[kEnumeratedFiles];
    AppId app;
    std::uint32_t start;
};

struct DownloadUgcPayload {
    std::int32_t result;
    std::uint64_t file;
    AppId app;
    std::int32_t size;
    char name[260];
    SteamId owner;
};

// RemoteStorageGetPublishedFileDetailsResult_t.
struct PublishedFileDetailsPayload {
    std::int32_t result;
    std::uint64_t item;
    AppId creator_app;
    AppId consumer_app;
    char title[129];
    char description[8000];
    std::uint64_t file;
    std::uint64_t preview_file;
    SteamId owner;
    std::uint32_t created;
    std::uint32_t updated;
    std::int32_t visibility;
    bool banned;
    char tags[1025];
    bool tags_truncated;
    char file_name[260];
    std::int32_t file_size;
    std::int32_t preview_file_size;
    char url[256];
    std::int32_t file_type;
    bool accepted_for_use;
};

struct PublishedItemVotesPayload {
    std::int32_t result;
    std::uint64_t item;
    std::int32_t votes_for;
    std::int32_t votes_against;
    std::int32_t reports;
    float score;
};

struct UserVoteDetailsPayload {
    std::int32_t result;
    std::uint64_t item;
    std::int32_t vote;
};

// SteamUGCDetails_t. `children` came with STEAMUGC_INTERFACE_VERSION002 and `total_size` with 020;
// an older game's struct ends before them.
struct UgcDetailsOut {
    std::uint64_t item;
    std::int32_t result;
    std::int32_t file_type;
    AppId creator_app;
    AppId consumer_app;
    char title[129];
    char description[8000];
    SteamId owner;
    std::uint32_t created;
    std::uint32_t updated;
    std::uint32_t added_to_list;
    std::int32_t visibility;
    bool banned;
    bool accepted_for_use;
    bool tags_truncated;
    char tags[1025];
    std::uint64_t file;
    std::uint64_t preview_file;
    char file_name[260];
    std::int32_t file_size;
    std::int32_t preview_file_size;
    char url[256];
    std::uint32_t votes_up;
    std::uint32_t votes_down;
    float score;
    std::uint32_t children;
    std::uint64_t total_size;
};

// SteamUGCRequestUGCDetailsResult_t, with SteamUGCDetails_t as it was before `total_size`.
struct UgcRequestDetailsPayload {
    char details[offsetof(UgcDetailsOut, total_size)];
    bool cached;
};

// The same from STEAMUGC_INTERFACE_VERSION020 on.
struct UgcRequestSizedDetailsPayload {
    UgcDetailsOut details;
    bool cached;
};

struct UgcQueryCompletedPayload {
    std::uint64_t query;
    std::int32_t result;
    std::uint32_t returned;
    std::uint32_t total;
    bool cached;
    char next_cursor[256];
};

struct UgcItemInstalledPayload {
    AppId app;
    std::uint64_t item;
    std::uint64_t legacy_file;
    std::uint64_t manifest;
};

struct UgcDownloadItemPayload {
    AppId app;
    std::uint64_t item;
    std::int32_t result;
};

struct UgcSetUserItemVotePayload {
    std::uint64_t item;
    std::int32_t result;
    bool up;
};

struct UgcGetUserItemVotePayload {
    std::uint64_t item;
    std::int32_t result;
    bool up;
    bool down;
    bool skipped;
};

// SteamParamStringArray_t: tags a game passes in.
struct StringArray {
    const char** strings;
    std::int32_t count;
};

// SteamNetworkingIdentity: a type, a size, then 128 bytes whose meaning the type gives.
struct NetworkingIdentity {
    std::int32_t type;
    std::int32_t size;
    std::uint8_t data[128];
};

struct SteamApiCallCompletedPayload {
    SteamAPICall call;
    std::int32_t callback;
    std::uint32_t param_size;
};

#ifndef _WIN32
#pragma pack(pop)
#endif

// ESteamAPICallFailure.
inline constexpr int kCallFailureNone = -1;
inline constexpr int kCallFailureInvalidHandle = 2;

} // namespace fumarole::steamclient

#ifndef _WIN32
static_assert(sizeof(fumarole::steamclient::UserStatsReceivedPayload) == 20,
              "callback payloads use the SDK's 4-byte packing outside Windows");
static_assert(sizeof(fumarole::steamclient::LeaderboardEntryOut) == 28);
#else
static_assert(sizeof(fumarole::steamclient::LeaderboardFindResultPayload) == 16);
static_assert(sizeof(fumarole::steamclient::LeaderboardScoreUploadedPayload) == 32);
static_assert(sizeof(fumarole::steamclient::LeaderboardEntryOut) == 32);
#endif
