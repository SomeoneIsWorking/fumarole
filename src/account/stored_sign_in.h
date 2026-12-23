#pragma once

#include "account/logon_refusal.h"
#include "account/token_store.h"

#include <chrono>
#include <filesystem>

namespace fumarole::account {

// How long Steam may refuse the stored sign-in before signing in again is offered. A choice, not a
// measure: the one limit seen lifted within 100 minutes.
inline constexpr std::chrono::hours kRefusedTooLong{24};

// The stored sign-in, for a logon: whether it can still be used, and what Steam's answer means for
// it. It never changes or removes the sign-in itself.
class StoredSignIn {
  public:
    // Throws when there is none, and `SignInEnded` when its token has run out by `now`.
    explicit StoredSignIn(const std::filesystem::path& config_dir,
                          std::chrono::sys_seconds now = current_time());

    const StoredAccount& account() const {
        return account_;
    }
    // Steam accepted it: refusals before this one count no more.
    void accepted() const;
    // Steam refused it at `now`: throws `SignInsRefused` for a limit that may lift, `SignInEnded`
    // once that has gone on for `kRefusedTooLong`, else `refusal`.
    [[noreturn]] void refused(const LogonRefused& refusal,
                              std::chrono::sys_seconds now = current_time()) const;

    static std::chrono::sys_seconds current_time();

  private:
    TokenStore store_;
    StoredAccount account_;
};

} // namespace fumarole::account
