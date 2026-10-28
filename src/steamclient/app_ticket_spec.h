#pragma once

#include "steamclient/interface_spec.h"

namespace fumarole::steamclient::specs {

// ISteamAppTicket has no flat-API exports; its one method is declared by open-steamworks
// (ISteamAppTicket001.h): (AppId_t, void*, uint32, uint32*, uint32*, uint32*, uint32*).
inline constexpr SlotSpec kSteamAppTicketSlots[] = {
    {"GetAppOwnershipTicketData", 7, false},
};
inline constexpr InterfaceSpec kSteamAppTicket{
    "ISteamAppTicket", "STEAMAPPTICKET_INTERFACE_VERSION001", kSteamAppTicketSlots};

} // namespace fumarole::steamclient::specs
