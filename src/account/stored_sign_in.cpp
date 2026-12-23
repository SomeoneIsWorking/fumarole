#include "account/stored_sign_in.h"

#include "account/refresh_token.h"
#include "cm/emsg.h"

#include <lucent/log.h>

#include <ctime>
#include <exception>
#include <optional>
#include <stdexcept>
#include <string>

namespace fumarole::account {

namespace {

// `at` as the player's clock shows it.
std::string local_time(std::chrono::sys_seconds at) {
    const std::time_t seconds = at.time_since_epoch().count();
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &seconds);
#else
    localtime_r(&seconds, &local);
#endif
    std::string text(sizeof "2026-12-31 23:59", '\0');
    text.resize(std::strftime(text.data(), text.size(), "%Y-%m-%d %H:%M", &local));
    return text;
}

} // namespace

StoredSignIn::StoredSignIn(const std::filesystem::path& config_dir, std::chrono::sys_seconds now)
    : store_(config_dir) {
    std::optional<StoredAccount> stored = store_.load();
    if (!stored) {
        throw std::runtime_error("not signed in; run `fumarole auth` first");
    }
    account_ = std::move(*stored);
    const std::optional<std::chrono::sys_seconds> expiry =
        refresh_token_expiry(account_.refresh_token);
    if (expiry && *expiry <= now) {
        throw SignInEnded("The Steam sign-in ran out on " + local_time(*expiry) +
                          ". Sign in to Steam again.");
    }
}

void StoredSignIn::accepted() const {
    try {
        store_.clear_refused_since();
    } catch (const std::exception& failure) {
        lucent::warn("session", "the time of the first refusal stays: {}", failure.what());
    }
}

void StoredSignIn::refused(const LogonRefused& refusal, std::chrono::sys_seconds now) const {
    if (refusal.eresult() != cm::kResultInvalidPassword) {
        throw refusal;
    }
    lucent::warn("session", "the stored sign-in: {}", refusal.what());
    std::optional<std::chrono::sys_seconds> since = store_.refused_since();
    // A time to come is a clock set back since.
    if (!since || *since > now) {
        since = now;
        try {
            store_.save_refused_since(now);
        } catch (const std::exception& failure) {
            lucent::warn("session", "the time of the first refusal is not kept: {}",
                         failure.what());
        }
    }
    if (now - *since >= kRefusedTooLong) {
        throw SignInEnded("Steam has refused this sign-in since " + local_time(*since) +
                          ". Sign in to Steam again.");
    }
    throw SignInsRefused();
}

std::chrono::sys_seconds StoredSignIn::current_time() {
    return std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
}

} // namespace fumarole::account
