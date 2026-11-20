#pragma once

#include "account/session.h"

#include <cstdint>
#include <string>

namespace fumarole::account {

// The account's login on Steam's websites (steamcommunity.com, store.steampowered.com).
struct WebLogin {
    std::uint64_t steam_id = 0;
    // The `steamLoginSecure` cookie's value: the steam id and a web access token. A secret.
    std::string login_secure;
};

// A web access token for the logged-on account, from its refresh token
// (Authentication.GenerateAccessTokenForApp). Throws when Steam refuses.
WebLogin web_login(Session& session, const StoredAccount& account);

} // namespace fumarole::account
