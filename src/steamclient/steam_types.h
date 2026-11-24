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

// Callback ids and payloads (k_iSteamUserCallbacks = 100, k_iSteamUtilsCallbacks = 700,
// k_iSteamUserStatsCallbacks = 1100, k_iClientRemoteStorageCallbacks = 1300,
// k_iSteamInventoryCallbacks = 4700). Payloads use the SDK's packing: 8 bytes on Windows,
// which is natural alignment for these fields, and 4 on macOS and Linux
// (VALVE_CALLBACK_PACK_SMALL), where a 64-bit field may sit at an offset of 4 modulo 8.
inline constexpr int kSteamServersConnected = 101;
inline constexpr int kSteamServerConnectFailure = 102;
inline constexpr int kEncryptedAppTicketResponse = 154;
inline constexpr int kGetAuthSessionTicketResponse = 163;
inline constexpr int kSteamApiCallCompleted = 703;
inline constexpr int kUserStatsReceived = 1101;
inline constexpr int kUserStatsStored = 1102;
inline constexpr int kUserAchievementStored = 1103;
inline constexpr int kRemoteStorageFileWriteAsyncComplete = 1331;
inline constexpr int kRemoteStorageFileReadAsyncComplete = 1332;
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

struct RemoteStorageFileWriteAsyncCompletePayload {
    std::int32_t result;
};

struct RemoteStorageFileReadAsyncCompletePayload {
    SteamAPICall call;
    std::int32_t result;
    std::uint32_t offset;
    std::uint32_t read;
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
#endif
