#pragma once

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

// CallbackMsg_t, filled by Steam_BGetCallback.
struct CallbackMsg {
    HSteamUser user;
    std::int32_t callback;
    std::uint8_t* param;
    std::int32_t param_size;
};

// Callback ids and payloads (k_iSteamUserCallbacks = 100, k_iSteamUtilsCallbacks = 700).
inline constexpr int kSteamServersConnected = 101;
inline constexpr int kSteamServerConnectFailure = 102;
inline constexpr int kEncryptedAppTicketResponse = 154;
inline constexpr int kGetAuthSessionTicketResponse = 163;
inline constexpr int kSteamApiCallCompleted = 703;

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

struct SteamApiCallCompletedPayload {
    SteamAPICall call;
    std::int32_t callback;
    std::uint32_t param_size;
};

// ESteamAPICallFailure.
inline constexpr int kCallFailureNone = -1;
inline constexpr int kCallFailureInvalidHandle = 2;

} // namespace fumarole::steamclient
