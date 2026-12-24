#pragma once

#include <cstdint>

namespace fumarole::cm {

// Steam CM message ids (EMsg); values from the CM wire protocol.
enum class EMsg : std::uint16_t {
    Invalid = 0,
    Multi = 1,
    DestJobFailed = 113,
    ServiceMethod = 146,
    ServiceMethodResponse = 147,
    ServiceMethodCallFromClient = 151,
    ServiceMethodSendToClient = 152,
    ClientHeartBeat = 703,
    ClientLogOff = 706,
    ClientChangeStatus = 716,
    ClientLogOnResponse = 751,
    ClientLoggedOff = 757,
    ClientPersonaState = 766,
    ClientFriendsList = 767,
    ClientAccountInfo = 768,
    ClientGameConnectTokens = 779,
    ClientLicenseList = 780,
    ClientRequestFriendData = 815,
    ClientGetUserStats = 818,
    ClientGetUserStatsResponse = 819,
    ClientStoreUserStatsResponse = 821,
    ClientSessionToken = 850,
    ClientGetAppOwnershipTicket = 857,
    ClientGetAppOwnershipTicketResponse = 858,
    ClientServerUnavailable = 5500,
    ClientLBSSetScore = 5414,
    ClientLBSSetScoreResponse = 5415,
    ClientLBSFindOrCreateLB = 5416,
    ClientLBSFindOrCreateLBResponse = 5417,
    ClientLBSGetLBEntries = 5418,
    ClientLBSGetLBEntriesResponse = 5419,
    ClientTicketAuthComplete = 5429,
    ClientAuthList = 5432,
    ClientGetDepotDecryptionKey = 5438,
    ClientGetDepotDecryptionKeyResponse = 5439,
    ClientStoreUserStats2 = 5466,
    ClientLogon = 5514,
    ClientRequestEncryptedAppTicket = 5526,
    ClientRequestEncryptedAppTicketResponse = 5527,
    ClientLBSSetUGC = 5529,
    ClientLBSSetUGCResponse = 5530,
    ClientRequestFreeLicense = 5572,
    ClientRequestFreeLicenseResponse = 5573,
    ClientAuthListAck = 5575,
    ClientPICSProductInfoRequest = 8903,
    ClientPICSProductInfoResponse = 8904,
    ClientPICSAccessTokenRequest = 8905,
    ClientPICSAccessTokenResponse = 8906,
    ServiceMethodCallFromClientNonAuthed = 9804,
    ClientHello = 9805,
};

inline constexpr std::uint32_t kProtoMask = 0x80000000U;
inline constexpr std::uint32_t kProtocolVersion = 65580;
inline constexpr std::uint64_t kNoJob = ~0ULL;

// EResult values the client branches on.
inline constexpr int kResultOk = 1;
inline constexpr int kResultFail = 2;
inline constexpr int kResultInvalidPassword = 5;
inline constexpr int kResultFileNotFound = 9;
inline constexpr int kResultAccessDenied = 15;
inline constexpr int kResultExpired = 27;
inline constexpr int kResultTooManyPending = 108;

} // namespace fumarole::cm
