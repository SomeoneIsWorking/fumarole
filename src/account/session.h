#pragma once

#include "account/stored_sign_in.h"
#include "account/token_store.h"
#include "cm/client.h"

#include <steammessages_clientserver.pb.h>

#include <cstdint>
#include <deque>
#include <future>
#include <mutex>
#include <optional>
#include <string>

namespace fumarole::account {

// The language fumarole's client logs on with; it also picks depots and answers a game's
// language questions.
inline constexpr const char* kClientLanguage = "english";

// The machine name Steam shows for this client (logon, cloud uploads and launches).
inline constexpr const char* kMachineName = "fumarole";

// EOSType of a Linux client, the OS fumarole reports.
inline constexpr int kOsTypeLinuxUnknown = -203;

// A logged-on CM session for the stored account (refresh-token logon).
class Session {
  public:
    // `client_instance_id` asks to continue an earlier logon's client instance (0: a new one).
    // Throws `LogonRefused` when Steam refuses.
    Session(cm::Client& client, const StoredAccount& account, std::uint64_t client_instance_id = 0);
    // With the stored sign-in, which gets Steam's answer; throws as `StoredSignIn::refused` does.
    Session(cm::Client& client, const StoredSignIn& sign_in, std::uint64_t client_instance_id = 0);
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    std::uint64_t steam_id() const {
        return steam_id_;
    }
    // The CM's cell for this connection, for picking nearby content servers.
    std::uint32_t cell_id() const {
        return cell_id_;
    }
    cm::Client& client() {
        return client_;
    }
    // The account's licence list as Steam sent it after logon.
    const CMsgClientLicenseList& licence_list();
    // Asks Steam for the free licence of an app given away to every account (a demo, a
    // free-to-play game), after which `licence_list` holds it. False when Steam grants none: the
    // app is not free.
    bool request_free_licence(std::uint32_t app_id);
    // Steam's clock at logon, Unix seconds.
    std::uint32_t server_time_at_logon() const {
        return server_time_at_logon_;
    }
    // The id Steam gave this client instance at logon; cloud calls name the client by it.
    std::uint64_t client_instance_id() const {
        return client_instance_id_;
    }
    // The account's public IPv4 address as the CM saw it, host order; 0 if not IPv4.
    std::uint32_t public_ip() const {
        return public_ip_;
    }
    // Takes the oldest game connect token Steam handed out, if any are left.
    std::optional<std::string> take_game_connect_token();
    std::size_t game_connect_tokens_left();
    // Persona name and IP country from ClientAccountInfo; empty until Steam sends it.
    std::string persona_name();
    std::string ip_country();

  private:
    // Waits for the licence list `licence_packet_` promises.
    void receive_licences();

    cm::Client& client_;
    std::uint64_t steam_id_ = 0;
    std::uint32_t cell_id_ = 0;
    std::uint32_t server_time_at_logon_ = 0;
    std::uint32_t public_ip_ = 0;
    std::uint64_t client_instance_id_ = 0;
    std::future<cm::Packet> licence_packet_;
    CMsgClientLicenseList licences_;
    bool licences_ready_ = false;
    std::mutex mutex_;
    std::deque<std::string> tokens_;
    std::string persona_name_;
    std::string ip_country_;
};

} // namespace fumarole::account
