#include "steamclient/client.h"
#include "steamclient/served.h"

#include <lucent/log.h>

#include <cstring>

// ISteamAppTicket: the app ownership ticket Steam signs for the account, with offsets into it.
namespace fumarole::steamclient {

namespace {

// The Steamworks ABI fixes this signature.
// NOLINTBEGIN(bugprone-easily-swappable-parameters)
std::uint32_t FUMAROLE_THISCALL ownership_ticket_data(Interface* self, AppId app, void* buffer,
                                                      std::uint32_t buffer_size,
                                                      std::uint32_t* app_id_offset,
                                                      std::uint32_t* steam_id_offset,
                                                      std::uint32_t* signature_offset,
                                                      std::uint32_t* signature_size) {
    // NOLINTEND(bugprone-easily-swappable-parameters)
    account::OwnershipTicket ticket = self->client->connection().ownership_ticket(app);
    lucent::info("steamclient", "GetAppOwnershipTicketData({}) -> EResult {} from Steam, {} bytes",
                 app, ticket.eresult, ticket.bytes.size());
    account::OwnershipTicketCheck check = account::Tickets::inspect(ticket.bytes);
    if (ticket.eresult != cm::kResultOk || !check.well_formed || buffer == nullptr ||
        buffer_size < ticket.bytes.size()) {
        return 0;
    }
    std::memcpy(buffer, ticket.bytes.data(), ticket.bytes.size());
    *app_id_offset = account::kTicketAppIdOffset;
    *steam_id_offset = account::kTicketSteamIdOffset;
    *signature_offset = check.signed_length;
    *signature_size = account::kTicketSignatureSize;
    return static_cast<std::uint32_t>(ticket.bytes.size());
}

} // namespace

std::vector<ServedMethod> app_ticket_methods() {
    return {
        serve("GetAppOwnershipTicketData", &ownership_ticket_data),
    };
}

} // namespace fumarole::steamclient
