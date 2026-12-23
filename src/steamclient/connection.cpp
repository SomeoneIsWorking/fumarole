#include "steamclient/connection.h"

#include "account/stored_sign_in.h"

#include <lucent/log.h>

#include <algorithm>

namespace fumarole::steamclient {

namespace {

// Sign-in normally takes a few seconds: CM directory, logon, licence list, package info.
constexpr auto kSignInTimeout = std::chrono::seconds(90);
// Steam sends the friends list with the logon's other first messages.
constexpr auto kFriendsListTimeout = std::chrono::seconds(10);

} // namespace

Connection::Connection(const Config& config, Callbacks& callbacks)
    : callbacks_(callbacks), app_id_(config.app_id().value_or(0)) {
    std::optional<account::StoredSignIn> sign_in;
    try {
        sign_in.emplace(config.config_dir());
    } catch (const std::exception& failure) {
        lucent::error("steamclient", "no usable fumarole account in {}: {}",
                      config.config_dir().string(), failure.what());
        state_ = State::Failed;
        SteamServerConnectFailurePayload payload{cm::kResultFail, false};
        callbacks_.post(kSteamServerConnectFailure, payload);
        return;
    }
    stored_steam_id_ = sign_in->account().steam_id;
    worker_ = std::thread([this, sign_in = std::move(*sign_in),
                           data_dir = config.data_dir()]() mutable {
        auto signed_in = std::make_unique<Account>();
        Ownership ownership;
        try {
            lucent::info("steamclient", "signing in with fumarole's stored account");
            signed_in->personas = std::make_unique<account::Personas>(signed_in->client);
            signed_in->personas->on_change([this](std::uint64_t steam_id, std::uint32_t changed) {
                callbacks_.post(
                    kPersonaStateChange,
                    PersonaStateChangePayload{steam_id, static_cast<std::int32_t>(changed)});
            });
            signed_in->friends =
                std::make_unique<account::Friends>(signed_in->client, *signed_in->personas);
            signed_in->friends->on_change([this](std::uint64_t steam_id) {
                callbacks_.post(kPersonaStateChange,
                                PersonaStateChangePayload{
                                    steam_id, static_cast<std::int32_t>(
                                                  account::kPersonaChangeRelationshipChanged)});
            });
            signed_in->session = std::make_unique<account::Session>(signed_in->client, sign_in);
            signed_in->published_files =
                std::make_unique<workshop::PublishedFiles>(*signed_in->session);
            signed_in->licences = std::make_unique<account::Licences>(*signed_in->session);
            ownership.apps = signed_in->licences->owned_apps();
            ownership.active_licences = signed_in->licences->active_packages();
            signed_in->tickets = std::make_unique<account::Tickets>(*signed_in->session);
            signed_in->auth_tickets =
                std::make_unique<account::AuthTickets>(*signed_in->session, *signed_in->tickets);
            signed_in->auth_tickets->on_acknowledged([this](std::uint32_t crc) {
                auth_ticket_acknowledged(crc);
            });
            if (!signed_in->friends->wait_loaded(kFriendsListTimeout)) {
                lucent::warn("steamclient", "no friends list from Steam after logon");
            }
            if (app_id_ != 0) {
                account::ProductInfo product_info(signed_in->client);
                signed_in->app_info = product_info.app(app_id_);
                ownership.dlc =
                    account::app_dlc(product_info, signed_in->app_info, *signed_in->licences);
                signed_in->user_stats = std::make_unique<stats::UserStats>(
                    signed_in->client, app_id_, signed_in->session->steam_id(),
                    stats::StatsFiles(data_dir, app_id_, signed_in->session->steam_id()));
                signed_in->leaderboards =
                    std::make_unique<stats::Leaderboards>(signed_in->client, app_id_);
            }
        } catch (const std::exception& failure) {
            lucent::error("steamclient", "sign-in failed: {}", failure.what());
            {
                std::lock_guard lock(mutex_);
                state_ = State::Failed;
            }
            changed_.notify_all();
            SteamServerConnectFailurePayload payload{cm::kResultFail, false};
            callbacks_.post(kSteamServerConnectFailure, payload);
            return;
        }
        {
            std::lock_guard lock(mutex_);
            ownership_ = std::move(ownership);
            if (state_ == State::Stopped) {
                return;
            }
            account_ = std::move(signed_in);
            signed_in_at_ = std::chrono::steady_clock::now();
            state_ = State::SignedIn;
        }
        changed_.notify_all();
        lucent::info("steamclient",
                     "signed in: {} active licences and {} friends list entries from Steam",
                     account_->licences->active_packages(), account_->friends->list().size());
        callbacks_.post(kSteamServersConnected, std::string(1, '\0'));
        if (app_id_ != 0) {
            // Steam fetches the running app's stats when it starts.
            run_on_worker([this] {
                request_user_stats();
            });
        }
        run_worker();
    });
}

// A failed join leaves nothing to recover; terminating is the right outcome.
// NOLINTNEXTLINE(bugprone-exception-escape)
Connection::~Connection() {
    stop();
}

void Connection::stop() {
    {
        std::lock_guard lock(mutex_);
        if (state_ == State::Stopped) {
            return;
        }
        state_ = State::Stopped;
    }
    changed_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
    std::unique_ptr<Account> account;
    {
        std::lock_guard lock(mutex_);
        account = std::move(account_);
    }
    account.reset();
    lucent::info("steamclient", "signed out");
}

void Connection::run_worker() {
    while (true) {
        std::function<void()> task;
        {
            std::unique_lock lock(mutex_);
            changed_.wait(lock, [this] {
                return state_ == State::Stopped || !tasks_.empty();
            });
            if (state_ == State::Stopped) {
                return;
            }
            task = std::move(tasks_.front());
            tasks_.pop_front();
        }
        task();
    }
}

void Connection::run_on_worker(std::function<void()> task) {
    {
        std::lock_guard lock(mutex_);
        tasks_.push_back(std::move(task));
    }
    changed_.notify_all();
}

bool Connection::signed_in() {
    std::lock_guard lock(mutex_);
    return state_ == State::SignedIn;
}

bool Connection::wait_signed_in() {
    std::unique_lock lock(mutex_);
    changed_.wait_for(lock, kSignInTimeout, [this] {
        return state_ != State::SigningIn;
    });
    return state_ == State::SignedIn;
}

std::uint64_t Connection::steam_id() {
    std::lock_guard lock(mutex_);
    return account_ ? account_->session->steam_id() : stored_steam_id_;
}

bool Connection::owns(AppId app) {
    wait_signed_in();
    std::lock_guard lock(mutex_);
    return ownership_.apps.contains(app);
}

std::size_t Connection::active_licences() {
    std::lock_guard lock(mutex_);
    return ownership_.active_licences;
}

std::string Connection::persona_name() {
    std::lock_guard lock(mutex_);
    return account_ ? account_->session->persona_name() : std::string();
}

std::string Connection::ip_country() {
    std::lock_guard lock(mutex_);
    return account_ ? account_->session->ip_country() : std::string();
}

std::uint32_t Connection::server_time() {
    std::lock_guard lock(mutex_);
    if (!account_) {
        return 0;
    }
    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::steady_clock::now() - signed_in_at_);
    return account_->session->server_time_at_logon() + static_cast<std::uint32_t>(elapsed.count());
}

account::OwnershipTicket Connection::ownership_ticket(AppId app) {
    account::Tickets* tickets = nullptr;
    if (wait_signed_in()) {
        std::lock_guard lock(mutex_);
        tickets = account_ ? account_->tickets.get() : nullptr;
    }
    if (tickets == nullptr) {
        return account::OwnershipTicket{cm::kResultFail, {}};
    }
    return tickets->app_ownership_ticket(app);
}

void Connection::request_encrypted_ticket(SteamAPICall call, AppId app, std::string user_data) {
    run_on_worker([this, call, app, user_data = std::move(user_data)] {
        EncryptedAppTicketResponsePayload payload{cm::kResultFail};
        account::Tickets* tickets = nullptr;
        if (wait_signed_in()) {
            std::lock_guard lock(mutex_);
            tickets = account_ ? account_->tickets.get() : nullptr;
        }
        if (tickets != nullptr) {
            try {
                account::EncryptedTicket ticket = tickets->encrypted_app_ticket(app, user_data);
                payload.result = ticket.eresult;
                std::lock_guard lock(mutex_);
                encrypted_ticket_.reset();
                if (ticket.eresult == cm::kResultOk) {
                    encrypted_ticket_ = ticket.ticket.SerializeAsString();
                }
            } catch (const std::exception& failure) {
                lucent::error("steamclient", "encrypted app ticket request failed: {}",
                              failure.what());
            }
        }
        lucent::info("steamclient", "RequestEncryptedAppTicket({}) -> EResult {} from Steam", app,
                     payload.result);
        callbacks_.complete_call(call, kEncryptedAppTicketResponse, payload);
    });
}

std::optional<std::string> Connection::encrypted_ticket() {
    std::lock_guard lock(mutex_);
    return encrypted_ticket_;
}

IssuedAuthTicket Connection::issue_auth_ticket(AppId app, const std::string& remote_identity) {
    account::AuthTickets* auth = nullptr;
    if (wait_signed_in()) {
        std::lock_guard lock(mutex_);
        auth = account_ ? account_->auth_tickets.get() : nullptr;
    }
    IssuedAuthTicket issued;
    if (auth == nullptr) {
        return issued;
    }
    account::AuthSessionTicket ticket = auth->issue(app, remote_identity);
    lucent::info("steamclient", "GetAuthSessionTicket({}) -> EResult {} from Steam, {} bytes", app,
                 ticket.eresult, ticket.bytes.size());
    if (ticket.eresult != cm::kResultOk) {
        return issued;
    }
    bool already_acknowledged = false;
    {
        std::lock_guard lock(mutex_);
        issued.handle = next_auth_ticket_++;
        issued.bytes = std::move(ticket.bytes);
        already_acknowledged = early_acks_.erase(ticket.crc) > 0;
        auth_tickets_[ticket.crc] = IssuedTicketState{issued.handle, already_acknowledged};
    }
    if (already_acknowledged) {
        post_auth_ticket_response(issued.handle);
    }
    return issued;
}

void Connection::cancel_auth_ticket(HAuthTicket handle) {
    account::AuthTickets* auth = nullptr;
    std::uint32_t crc = 0;
    {
        std::lock_guard lock(mutex_);
        for (auto it = auth_tickets_.begin(); it != auth_tickets_.end(); ++it) {
            if (it->second.handle == handle) {
                crc = it->first;
                auth_tickets_.erase(it);
                auth = account_ ? account_->auth_tickets.get() : nullptr;
                break;
            }
        }
    }
    if (auth != nullptr) {
        auth->cancel(crc);
    }
}

std::vector<account::Dlc> Connection::dlc() {
    wait_signed_in();
    std::lock_guard lock(mutex_);
    return ownership_.dlc;
}

bool Connection::owns_dlc(AppId app) {
    return std::ranges::any_of(dlc(), [app](const account::Dlc& entry) {
        return entry.app_id == app && entry.owned;
    });
}

std::string Connection::app_info_value(std::string_view keys) {
    if (!wait_signed_in()) {
        return {};
    }
    std::lock_guard lock(mutex_);
    return account_ ? std::string(account_->app_info.text(keys)) : std::string();
}

stats::UserStats* Connection::user_stats() {
    if (!wait_signed_in()) {
        return nullptr;
    }
    std::lock_guard lock(mutex_);
    return account_ ? account_->user_stats.get() : nullptr;
}

account::Personas* Connection::personas() {
    if (!wait_signed_in()) {
        return nullptr;
    }
    std::lock_guard lock(mutex_);
    return account_ ? account_->personas.get() : nullptr;
}

account::Friends* Connection::friends() {
    if (!wait_signed_in()) {
        return nullptr;
    }
    std::lock_guard lock(mutex_);
    return account_ ? account_->friends.get() : nullptr;
}

stats::Leaderboards* Connection::leaderboards() {
    if (!wait_signed_in()) {
        return nullptr;
    }
    std::lock_guard lock(mutex_);
    return account_ ? account_->leaderboards.get() : nullptr;
}

workshop::PublishedFiles* Connection::published_files() {
    if (!wait_signed_in()) {
        return nullptr;
    }
    std::lock_guard lock(mutex_);
    return account_ ? account_->published_files.get() : nullptr;
}

account::Session* Connection::session() {
    if (!wait_signed_in()) {
        return nullptr;
    }
    std::lock_guard lock(mutex_);
    return account_ ? account_->session.get() : nullptr;
}

void Connection::request_user_stats() {
    stats::UserStats* stats = user_stats();
    int eresult = cm::kResultFail;
    if (stats != nullptr) {
        try {
            eresult = stats->loaded() ? cm::kResultOk : stats->load();
        } catch (const std::exception& failure) {
            lucent::error("steamclient", "user stats request failed: {}", failure.what());
        }
    }
    lucent::info("steamclient",
                 "user stats of app {} -> EResult {} from Steam, UserStatsReceived posted", app_id_,
                 eresult);
    post_user_stats_received(eresult);
}

void Connection::post_user_stats_received(int eresult) {
    UserStatsReceivedPayload payload{app_id_, eresult, SteamId{steam_id()}};
    callbacks_.post(kUserStatsReceived, payload);
}

void Connection::store_user_stats() {
    stats::UserStats* stats = user_stats();
    stats::StoreResult result;
    result.eresult = cm::kResultFail;
    if (stats != nullptr && stats->loaded()) {
        try {
            result = stats->store();
        } catch (const std::exception& failure) {
            lucent::error("steamclient", "storing user stats failed: {}", failure.what());
            result.eresult = cm::kResultFail;
        }
    }
    lucent::info("steamclient",
                 "StoreStats({}) -> EResult {} from Steam, {} stats sent, {} reverted, {} "
                 "achievements newly unlocked",
                 app_id_, result.eresult, result.stats_sent, result.reverted,
                 result.unlocked.size());
    callbacks_.post(kUserStatsStored, UserStatsStoredPayload{app_id_, result.eresult});
    for (const std::string& name : result.unlocked) {
        lucent::info("steamclient", "achievement {} unlocked on the account", name);
        UserAchievementStoredPayload payload{};
        payload.game_id = app_id_;
        name.copy(payload.name, sizeof payload.name - 1);
        callbacks_.post(kUserAchievementStored, payload);
    }
}

void Connection::auth_ticket_acknowledged(std::uint32_t crc) {
    HAuthTicket handle = kInvalidAuthTicket;
    {
        std::lock_guard lock(mutex_);
        auto found = auth_tickets_.find(crc);
        if (found == auth_tickets_.end()) {
            early_acks_.insert(crc);
            return;
        }
        if (found->second.acknowledged) {
            return;
        }
        found->second.acknowledged = true;
        handle = found->second.handle;
    }
    post_auth_ticket_response(handle);
}

void Connection::post_auth_ticket_response(HAuthTicket handle) {
    lucent::info("steamclient", "Steam acknowledged auth session ticket {}", handle);
    GetAuthSessionTicketResponsePayload payload{handle, cm::kResultOk};
    callbacks_.post(kGetAuthSessionTicketResponse, payload);
}

} // namespace fumarole::steamclient
