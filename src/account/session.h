#pragma once

#include "account/token_store.h"
#include "cm/client.h"

#include <steammessages_clientserver.pb.h>

#include <cstdint>
#include <future>
#include <mutex>
#include <string>
#include <vector>

namespace fumarole::account {

// A logged-on CM session for the stored account (refresh-token logon).
class Session {
  public:
    Session(cm::Client& client, const StoredAccount& account);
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
    // Game connect tokens Steam handed out at logon, oldest first.
    std::vector<std::string> game_connect_tokens();

  private:
    cm::Client& client_;
    std::uint64_t steam_id_ = 0;
    std::uint32_t cell_id_ = 0;
    std::future<cm::Packet> licence_packet_;
    CMsgClientLicenseList licences_;
    bool licences_ready_ = false;
    std::mutex tokens_mutex_;
    std::vector<std::string> tokens_;
};

} // namespace fumarole::account
