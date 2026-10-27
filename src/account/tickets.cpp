#include "account/tickets.h"

#include <steammessages_clientserver.pb.h>

#include <zlib.h>

#include <cstring>

namespace fumarole::account {

namespace {

constexpr auto kTicketTimeout = std::chrono::seconds(30);
constexpr size_t kSignatureSize = 128;
constexpr size_t kOffsetSteamId = 8;
constexpr size_t kOffsetAppId = 16;
constexpr size_t kOffsetExpires = 36;

template <class T> T field(const std::string& bytes, size_t offset) {
    T value{};
    std::memcpy(&value, bytes.data() + offset, sizeof(T));
    return value;
}

} // namespace

OwnershipTicket Tickets::app_ownership_ticket(std::uint32_t app_id) {
    CMsgClientGetAppOwnershipTicket request;
    request.set_app_id(app_id);
    auto response = session_.client()
                        .call(cm::EMsg::ClientGetAppOwnershipTicket, request, kTicketTimeout)
                        .parse<CMsgClientGetAppOwnershipTicketResponse>();
    OwnershipTicket out;
    out.eresult = static_cast<int>(response.eresult());
    if (out.eresult == cm::kResultOk) {
        out.bytes = response.ticket();
    }
    return out;
}

EncryptedTicket Tickets::encrypted_app_ticket(std::uint32_t app_id, const std::string& user_data) {
    CMsgClientRequestEncryptedAppTicket request;
    request.set_app_id(app_id);
    request.set_userdata(user_data);
    auto response = session_.client()
                        .call(cm::EMsg::ClientRequestEncryptedAppTicket, request, kTicketTimeout)
                        .parse<CMsgClientRequestEncryptedAppTicketResponse>();
    EncryptedTicket out;
    out.eresult = response.eresult();
    if (out.eresult == cm::kResultOk) {
        out.ticket = response.encrypted_app_ticket();
    }
    return out;
}

OwnershipTicketCheck Tickets::inspect(const std::string& ticket) {
    OwnershipTicketCheck check;
    if (ticket.size() < kOffsetExpires + 4) {
        return check;
    }
    auto signed_length = field<std::uint32_t>(ticket, 0);
    check.steam_id = field<std::uint64_t>(ticket, kOffsetSteamId);
    check.app_id = field<std::uint32_t>(ticket, kOffsetAppId);
    check.expires = field<std::uint32_t>(ticket, kOffsetExpires);
    check.well_formed = signed_length + kSignatureSize <= ticket.size();
    return check;
}

bool Tickets::crc_matches(const EncryptedAppTicket& ticket) {
    const auto& data = ticket.encrypted_ticket();
    auto crc =
        crc32(0L, reinterpret_cast<const Bytef*>(data.data()), static_cast<uInt>(data.size()));
    return static_cast<std::uint32_t>(crc) == ticket.crc_encryptedticket();
}

} // namespace fumarole::account
