#pragma once

#include "account/session.h"

#include <encrypted_app_ticket.pb.h>

#include <cstdint>
#include <string>

namespace fumarole::account {

struct OwnershipTicket {
    int eresult = 0;
    std::string bytes;
};

struct EncryptedTicket {
    int eresult = 0;
    EncryptedAppTicket ticket;
};

// Fields of an app ownership ticket needed to judge it, never its signature or contents.
struct OwnershipTicketCheck {
    bool well_formed = false;
    std::uint64_t steam_id = 0;
    std::uint32_t app_id = 0;
    std::uint32_t expires = 0;
};

// Tickets requested from Steam for the session's account.
class Tickets {
  public:
    explicit Tickets(Session& session) : session_(session) {
    }

    OwnershipTicket app_ownership_ticket(std::uint32_t app_id);
    EncryptedTicket encrypted_app_ticket(std::uint32_t app_id, const std::string& user_data);

    static OwnershipTicketCheck inspect(const std::string& ticket);
    static bool crc_matches(const EncryptedAppTicket& ticket);

  private:
    Session& session_;
};

} // namespace fumarole::account
