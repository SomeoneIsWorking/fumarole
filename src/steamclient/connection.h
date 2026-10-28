#pragma once

#include "account/auth_tickets.h"
#include "account/licences.h"
#include "account/session.h"
#include "account/tickets.h"
#include "cm/client.h"
#include "config/config.h"
#include "steamclient/callbacks.h"
#include "steamclient/steam_types.h"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>

namespace fumarole::steamclient {

struct IssuedAuthTicket {
    HAuthTicket handle = kInvalidAuthTicket;
    std::string bytes;
};

// The game's signed-in Steam session: fumarole's stored account logged on to a CM on a worker
// thread, with its licences and ticket requests. Answers wait for sign-in; until it succeeds
// nothing is owned.
class Connection {
  public:
    Connection(const Config& config, Callbacks& callbacks);
    ~Connection();
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;

    // Logs off and joins the worker. Idempotent.
    void stop();

    bool signed_in();
    // Waits for sign-in to finish; true if it succeeded.
    bool wait_signed_in();
    // The stored account's steam id, then the logged-on one.
    std::uint64_t steam_id();

    // Ownership from the licence list; false if not signed in.
    bool owns(AppId app);
    std::size_t active_licences();
    std::string persona_name();
    std::string ip_country();
    // Steam's clock (Unix seconds); 0 before sign-in.
    std::uint32_t server_time();

    account::OwnershipTicket ownership_ticket(AppId app);
    // Requests an encrypted app ticket on the worker and completes `call` with
    // EncryptedAppTicketResponse_t.
    void request_encrypted_ticket(SteamAPICall call, AppId app, std::string user_data);
    std::optional<std::string> encrypted_ticket();
    // Builds and registers an auth session ticket; GetAuthSessionTicketResponse_t follows when
    // Steam acknowledges it.
    IssuedAuthTicket issue_auth_ticket(AppId app);
    void cancel_auth_ticket(HAuthTicket handle);

  private:
    struct Account {
        cm::Client client;
        std::unique_ptr<account::Session> session;
        std::unique_ptr<account::Licences> licences;
        std::unique_ptr<account::Tickets> tickets;
        std::unique_ptr<account::AuthTickets> auth_tickets;
    };
    enum class State : std::uint8_t { SigningIn, SignedIn, Failed, Stopped };

    void sign_in(const Config& config);
    void run_worker();
    void post_task(std::function<void()> task);
    void auth_ticket_acknowledged(std::uint32_t crc);
    void post_auth_ticket_response(HAuthTicket handle);

    Callbacks& callbacks_;
    std::mutex mutex_;
    std::condition_variable changed_;
    State state_ = State::SigningIn;
    std::uint64_t stored_steam_id_ = 0;
    std::unique_ptr<Account> account_;
    std::chrono::steady_clock::time_point signed_in_at_;
    std::deque<std::function<void()>> tasks_;
    std::optional<std::string> encrypted_ticket_;
    HAuthTicket next_auth_ticket_ = 1;
    struct IssuedTicketState {
        HAuthTicket handle = kInvalidAuthTicket;
        bool acknowledged = false;
    };
    // Issued tickets by CRC, and acknowledgements that arrived before their ticket was recorded.
    std::map<std::uint32_t, IssuedTicketState> auth_tickets_;
    std::set<std::uint32_t> early_acks_;
    std::thread worker_;
};

} // namespace fumarole::steamclient
