#pragma once

#include "account/auth_tickets.h"
#include "account/dlc.h"
#include "account/friends.h"
#include "account/licences.h"
#include "account/personas.h"
#include "account/session.h"
#include "account/tickets.h"
#include "cm/client.h"
#include "config/config.h"
#include "stats/leaderboards.h"
#include "stats/user_stats.h"
#include "steamclient/callbacks.h"
#include "steamclient/steam_types.h"
#include "workshop/published_files.h"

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
#include <string_view>
#include <thread>
#include <vector>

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
    // Runs `task` on the session's worker thread after the ones before it.
    void run_on_worker(std::function<void()> task);

    bool signed_in();
    // Waits for sign-in to finish; true if it succeeded.
    bool wait_signed_in();
    // The stored account's steam id, then the logged-on one.
    std::uint64_t steam_id();

    // Ownership from the licence list, still known after `stop`; false if sign-in never succeeded.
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
    // Builds and registers an auth session ticket, bound to `remote_identity` when it is not
    // empty; GetAuthSessionTicketResponse_t follows when Steam acknowledges it.
    IssuedAuthTicket issue_auth_ticket(AppId app, const std::string& remote_identity);
    void cancel_auth_ticket(HAuthTicket handle);

    // The running app's DLC from its app info and the licences, known as long as `owns` is.
    std::vector<account::Dlc> dlc();
    // Whether `app` is one of the running app's DLC and the account owns it.
    bool owns_dlc(AppId app);
    // A value from the running app's PICS app info ("ufs/quota"); empty if absent.
    std::string app_info_value(std::string_view keys);

    // The account's stats for the running app; null if not signed in. Loaded once on the worker
    // after sign-in.
    stats::UserStats* user_stats();
    // On the worker: loads the stats if they are not loaded and posts UserStatsReceived_t.
    void request_user_stats();
    // On the worker: sends changed stats and posts UserStatsStored_t, then
    // UserAchievementStored_t for each achievement Steam now records as unlocked.
    void store_user_stats();
    // Other users' persona names; null if not signed in. A name that arrives posts
    // PersonaStateChange_t.
    account::Personas* personas();
    // The account's friends list; null if not signed in. A relationship that changes posts
    // PersonaStateChange_t.
    account::Friends* friends();
    // The running app's leaderboards; null if not signed in. Its calls belong on the worker.
    stats::Leaderboards* leaderboards();
    // Steam's Workshop service; null if not signed in.
    workshop::PublishedFiles* published_files();
    // The session itself; null if not signed in. Valid until stop().
    account::Session* session();

  private:
    struct Account {
        cm::Client client;
        // Before the session: Steam sends the friends list and their personas right after logon.
        std::unique_ptr<account::Personas> personas;
        std::unique_ptr<account::Friends> friends;
        std::unique_ptr<account::Session> session;
        std::unique_ptr<account::Licences> licences;
        std::unique_ptr<account::Tickets> tickets;
        std::unique_ptr<account::AuthTickets> auth_tickets;
        kv::Node app_info;
        std::unique_ptr<stats::UserStats> user_stats;
        std::unique_ptr<stats::Leaderboards> leaderboards;
        std::unique_ptr<workshop::PublishedFiles> published_files;
    };
    // What the account owns, as Steam said at sign-in.
    struct Ownership {
        std::set<AppId> apps;
        std::size_t active_licences = 0;
        std::vector<account::Dlc> dlc;
    };
    enum class State : std::uint8_t { SigningIn, SignedIn, Failed, Stopped };

    void sign_in(const Config& config);
    void run_worker();
    void auth_ticket_acknowledged(std::uint32_t crc);
    void post_auth_ticket_response(HAuthTicket handle);

    void post_user_stats_received(int eresult);

    Callbacks& callbacks_;
    AppId app_id_ = 0;
    std::mutex mutex_;
    std::condition_variable changed_;
    State state_ = State::SigningIn;
    std::uint64_t stored_steam_id_ = 0;
    std::unique_ptr<Account> account_;
    Ownership ownership_;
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
