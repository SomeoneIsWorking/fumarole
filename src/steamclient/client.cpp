#include "steamclient/client.h"

#include "steamclient/served.h"

#include <lucent/log.h>

namespace fumarole::steamclient {

namespace {

constexpr HSteamUser kGlobalUser = 1;
constexpr HSteamUser kGameServerUser = 2;

} // namespace

Client::Client(const Config& config)
    : app_id_(config.app_id().value_or(0)), app_install_dir_(config.app_install_dir()),
      app_build_id_(config.app_build_id()), started_(std::chrono::steady_clock::now()),
      callbacks_(kGlobalUser), game_server_callbacks_(kGameServerUser),
      user_data_(config.data_dir(), app_id_), cloud_store_(user_data_.remote_dir()),
      connection_(config, callbacks_),
      workshop_(config.data_dir(), app_id_, connection_, callbacks_) {
    lucent::info("steamclient", "fumarole steamclient loaded for app {}", app_id_);
    if (app_id_ == 0) {
        lucent::error("steamclient", "no app id: SteamAppId and SteamGameId are unset");
    }
}

Client::~Client() {
    workshop_.stop();
    connection_.stop();
}

Interface* Client::interface(std::string_view version) {
    std::lock_guard lock(mutex_);
    auto found = instances_.find(version);
    if (found != instances_.end()) {
        return &found->second->object;
    }
    for (const InterfaceSpec* spec : known_interfaces()) {
        if (spec->version != version) {
            continue;
        }
        auto instance = std::make_unique<Instance>();
        instance->vtable = build_vtable(*spec, served_methods(*spec));
        instance->object.vtable = instance->vtable.data();
        instance->object.client = this;
        instance->object.spec = spec;
        Interface* object = &instance->object;
        instances_.emplace(std::string(version), std::move(instance));
        lucent::info("steamclient", "interface {}", version);
        return object;
    }
    lucent::error("steamclient", "unknown interface version {}", version);
    return nullptr;
}

HSteamPipe Client::create_pipe() {
    std::lock_guard lock(mutex_);
    HSteamPipe pipe = next_pipe_++;
    pipes_.insert(pipe);
    return pipe;
}

bool Client::release_pipe(HSteamPipe pipe) {
    std::lock_guard lock(mutex_);
    if (pipe == game_server_pipe_) {
        game_server_pipe_ = 0;
    }
    return pipes_.erase(pipe) > 0;
}

HSteamUser Client::connect_global_user(HSteamPipe pipe) {
    std::lock_guard lock(mutex_);
    if (!pipes_.contains(pipe)) {
        return 0;
    }
    user_connected_ = true;
    return kGlobalUser;
}

HSteamUser Client::create_game_server_user(HSteamPipe& pipe) {
    if (pipe == 0) {
        pipe = create_pipe();
    }
    std::lock_guard lock(mutex_);
    if (!pipes_.contains(pipe)) {
        return 0;
    }
    game_server_pipe_ = pipe;
    lucent::info("steamclient", "game server user on pipe {}", pipe);
    return kGameServerUser;
}

Callbacks& Client::callbacks_of(HSteamPipe pipe) {
    std::lock_guard lock(mutex_);
    return pipe != 0 && pipe == game_server_pipe_ ? game_server_callbacks_ : callbacks_;
}

void Client::release_user(HSteamPipe /*pipe*/, HSteamUser user) {
    std::lock_guard lock(mutex_);
    if (user == kGlobalUser) {
        user_connected_ = false;
    }
}

namespace {

const char* keep(std::string& held, std::string value) {
    if (held != value) {
        held = std::move(value);
    }
    return held.c_str();
}

} // namespace

const char* Client::persona_name() {
    std::string value = connection_.persona_name();
    std::lock_guard lock(mutex_);
    return keep(persona_name_, std::move(value));
}

const char* Client::ip_country() {
    std::string value = connection_.ip_country();
    std::lock_guard lock(mutex_);
    return keep(ip_country_, std::move(value));
}

bool Client::first_call(std::string key) {
    std::lock_guard lock(mutex_);
    return seen_calls_.insert(std::move(key)).second;
}

const char* Client::kept(std::string text) {
    std::lock_guard lock(mutex_);
    return kept_strings_.insert(std::move(text)).first->c_str();
}

bool Client::shut_down_if_all_pipes_closed() {
    {
        std::lock_guard lock(mutex_);
        if (!pipes_.empty()) {
            return false;
        }
        if (shut_down_) {
            return true;
        }
        shut_down_ = true;
    }
    workshop_.stop();
    connection_.stop();
    std::set<std::string> changed = cloud_store_.changed();
    lucent::info("steamclient",
                 "cloud: {} files changed by the game in {}; the host syncs after exit",
                 changed.size(), user_data_.remote_dir().string());
    gaps_.summarize();
    return true;
}

} // namespace fumarole::steamclient
