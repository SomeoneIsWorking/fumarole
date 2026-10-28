#include "steamclient/connection.h"

#include "account/token_store.h"

#include <lucent/log.h>

namespace fumarole::steamclient {

namespace {

// Sign-in normally takes a few seconds: CM directory, logon, licence list, package info.
constexpr auto kSignInTimeout = std::chrono::seconds(90);

} // namespace

Connection::Connection(const Config& config, Callbacks& callbacks) : callbacks_(callbacks) {
    std::optional<account::StoredAccount> stored;
    try {
        stored = account::TokenStore(config.config_dir()).load();
    } catch (const std::exception& failure) {
        lucent::error("steamclient", "stored account unreadable: {}", failure.what());
    }
    if (!stored) {
        lucent::error("steamclient", "no fumarole account in {}; run `fumarole auth` first",
                      config.config_dir().string());
        state_ = State::Failed;
        SteamServerConnectFailurePayload failure{cm::kResultFail, false};
        callbacks_.post(kSteamServerConnectFailure, failure);
        return;
    }
    stored_steam_id_ = stored->steam_id;
    worker_ = std::thread([this, account = std::move(*stored)]() mutable {
        auto signed_in = std::make_unique<Account>();
        try {
            lucent::info("steamclient", "signing in with fumarole's stored account");
            signed_in->session = std::make_unique<account::Session>(signed_in->client, account);
            signed_in->licences = std::make_unique<account::Licences>(*signed_in->session);
            signed_in->tickets = std::make_unique<account::Tickets>(*signed_in->session);
            signed_in->auth_tickets =
                std::make_unique<account::AuthTickets>(*signed_in->session, *signed_in->tickets);
            signed_in->auth_tickets->on_acknowledged([this](std::uint32_t crc) {
                auth_ticket_acknowledged(crc);
            });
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
            account_ = std::move(signed_in);
            signed_in_at_ = std::chrono::steady_clock::now();
            state_ = State::SignedIn;
        }
        changed_.notify_all();
        lucent::info("steamclient", "signed in: {} active licences from Steam",
                     account_->licences->active_packages());
        callbacks_.post(kSteamServersConnected, std::string(1, '\0'));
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

void Connection::post_task(std::function<void()> task) {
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
    if (!wait_signed_in()) {
        return false;
    }
    std::lock_guard lock(mutex_);
    return account_ && account_->licences->owns(app);
}

std::size_t Connection::active_licences() {
    std::lock_guard lock(mutex_);
    return account_ ? account_->licences->active_packages() : 0;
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
    post_task([this, call, app, user_data = std::move(user_data)] {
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

IssuedAuthTicket Connection::issue_auth_ticket(AppId app) {
    account::AuthTickets* auth = nullptr;
    if (wait_signed_in()) {
        std::lock_guard lock(mutex_);
        auth = account_ ? account_->auth_tickets.get() : nullptr;
    }
    IssuedAuthTicket issued;
    if (auth == nullptr) {
        return issued;
    }
    account::AuthSessionTicket ticket = auth->issue(app);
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
