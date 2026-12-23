#pragma once

#include "cloud/local_store.h"
#include "config/config.h"
#include "steamclient/callbacks.h"
#include "steamclient/connection.h"
#include "steamclient/gap_log.h"
#include "steamclient/remote_storage_state.h"
#include "steamclient/steam_types.h"
#include "steamclient/vtable.h"
#include "steamclient/workshop_items.h"
#include "steamclient/workshop_queries.h"
#include "userdata/app_user_data.h"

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
    // The game's own server in this process: a user on `pipe`, with its own callbacks. A `pipe` of
    // 0 is given a new one.
    HSteamUser create_game_server_user(HSteamPipe& pipe);
    void release_user(HSteamPipe pipe, HSteamUser user);
    // Signs out and reports gaps once every pipe is released.
    bool shut_down_if_all_pipes_closed();

    AppId app_id() const {
        return app_id_;
    }
    // The running app's install directory, as the game sees it, and its build id; empty and 0 when
    // the launch did not say.
    const std::string& app_install_dir() const {
        return app_install_dir_;
    }
    std::uint32_t app_build_id() const {
        return app_build_id_;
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
    Callbacks& game_server_callbacks() {
        return game_server_callbacks_;
    }
    // The queue the game pumps through `pipe`.
    Callbacks& callbacks_of(HSteamPipe pipe);
    GapLog& gaps() {
        return gaps_;
    }
    const userdata::AppUserData& user_data() const {
        return user_data_;
    }
    cloud::LocalStore& cloud_store() {
        return cloud_store_;
    }
    RemoteStorageState& remote_storage() {
        return remote_storage_;
    }
    WorkshopItems& workshop() {
        return workshop_;
    }
    WorkshopQueries& workshop_queries() {
        return workshop_queries_;
    }
    // True the first time `key` is seen, for logging a frequently called method once per subject.
    bool first_call(std::string key);
    // A C string that stays valid for the client's life; the same text gives the same pointer.
    const char* kept(std::string text);
    std::chrono::steady_clock::time_point started() const {
        return started_;
    }

  private:
    struct Instance {
        Interface object;
        std::vector<const void*> vtable;
    };

    AppId app_id_ = 0;
    std::string app_install_dir_;
    std::uint32_t app_build_id_ = 0;
    std::chrono::steady_clock::time_point started_;
    Callbacks callbacks_;
    Callbacks game_server_callbacks_;
    GapLog gaps_;
    userdata::AppUserData user_data_;
    cloud::LocalStore cloud_store_;
    RemoteStorageState remote_storage_;
    Connection connection_;
    WorkshopQueries workshop_queries_;
    WorkshopItems workshop_;
    mutable std::mutex mutex_;
    std::map<std::string, std::unique_ptr<Instance>, std::less<>> instances_;
    std::set<HSteamPipe> pipes_;
    HSteamPipe next_pipe_ = 1;
    HSteamPipe game_server_pipe_ = 0;
    bool user_connected_ = false;
    bool shut_down_ = false;
    std::set<std::string, std::less<>> seen_calls_;
    std::set<std::string, std::less<>> kept_strings_;
    std::string persona_name_;
    std::string ip_country_;
};

} // namespace fumarole::steamclient
