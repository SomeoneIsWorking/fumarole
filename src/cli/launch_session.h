#pragma once

#include "account/session.h"
#include "account/stored_sign_in.h"
#include "cm/client.h"
#include "config/config.h"

#include <cstdint>
#include <memory>

namespace fumarole::cli {

// The one logon a launch makes: held while the game runs, so its exit sync needs no other.
class LaunchSession {
  public:
    explicit LaunchSession(const Config& config);

    account::Session& session() {
        return logon_->session;
    }
    // After the game: the same logon while Steam still answers on it, else (a suspended machine, a
    // lost network) a new one that continues its client instance.
    account::Session& after_game(std::uint32_t app_id);

  private:
    struct Logon {
        Logon(const account::StoredSignIn& sign_in, std::uint64_t client_instance_id)
            : session(client, sign_in, client_instance_id) {
        }
        cm::Client client;
        account::Session session;
    };

    bool answers(std::uint32_t app_id);

    account::StoredSignIn sign_in_;
    std::unique_ptr<Logon> logon_;
};

} // namespace fumarole::cli
