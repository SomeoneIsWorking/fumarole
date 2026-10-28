#pragma once

#include "account/session.h"
#include "account/tickets.h"

#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace fumarole::account {

struct AuthSessionTicket {
    int eresult = 0;
    // Game connect token, session header and app ownership ticket, as handed to a game server.
    std::string bytes;
    // CRC32 of the part registered with Steam (token and session header); identifies the ticket.
    std::uint32_t crc = 0;
};

// Auth session tickets (ISteamUser::GetAuthSessionTicket): built from a game connect token and an
// app ownership ticket, and registered with Steam through ClientAuthList so a game server can
// validate them.
class AuthTickets {
  public:
    using Acknowledged = std::function<void(std::uint32_t crc)>;

    AuthTickets(Session& session, Tickets& tickets);

    // Runs on the CM reader thread for each ticket Steam acknowledges as registered.
    void on_acknowledged(Acknowledged handler);
    // `remote_identity` binds the ticket to the system that will validate it: the identity's string
    // form ("steamid:...", "ip:...", "str:...") registered as the ticket's server secret; empty for
    // an unbound ticket.
    AuthSessionTicket issue(std::uint32_t app_id, const std::string& remote_identity);
    void cancel(std::uint32_t crc);

  private:
    void send_list();

    Session& session_;
    Tickets& tickets_;
    std::mutex mutex_;
    std::map<std::uint32_t, CMsgAuthTicket> active_;
    std::uint32_t sequence_ = 0;
    Acknowledged acknowledged_;
};

} // namespace fumarole::account
