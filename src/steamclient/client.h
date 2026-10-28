#pragma once

#include "config/config.h"
#include "steamclient/callbacks.h"
#include "steamclient/connection.h"
#include "steamclient/gap_log.h"
#include "steamclient/steam_types.h"
#include "steamclient/vtable.h"

#include <chrono>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace fumarole::steamclient {

// fumarole's steamclient inside a game process: the interface objects the game's steam_api asks
// for, its pipe and user, the callback queue, and the signed-in connection behind them.
class Client {
  public:
    explicit Client(const Config& config);
    ~Client();
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    // The interface object for a version string, created on first request; null if unknown.
    Interface* interface(std::string_view version);

    HSteamPipe create_pipe();
    bool release_pipe(HSteamPipe pipe);
    // The one global user (signing in started when the client was created).
    HSteamUser connect_global_user(HSteamPipe pipe);
    void release_user(HSteamPipe pipe, HSteamUser user);
    // Signs out and reports gaps once every pipe is released.
    bool shut_down_if_all_pipes_closed();

    AppId app_id() const {
        return app_id_;
    }
    // Persona name and IP country as C strings that stay valid until they change.
    const char* persona_name();
    const char* ip_country();
    Connection& connection() {
        return connection_;
    }
    Callbacks& callbacks() {
        return callbacks_;
    }
    GapLog& gaps() {
        return gaps_;
    }
    std::chrono::steady_clock::time_point started() const {
        return started_;
    }

  private:
    struct Instance {
        Interface object;
        std::vector<const void*> vtable;
    };

    AppId app_id_ = 0;
    std::chrono::steady_clock::time_point started_;
    Callbacks callbacks_;
    GapLog gaps_;
    Connection connection_;
    mutable std::mutex mutex_;
    std::map<std::string, std::unique_ptr<Instance>, std::less<>> instances_;
    std::set<HSteamPipe> pipes_;
    HSteamPipe next_pipe_ = 1;
    bool user_connected_ = false;
    bool shut_down_ = false;
    std::string persona_name_;
    std::string ip_country_;
};

} // namespace fumarole::steamclient
