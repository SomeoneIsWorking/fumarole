#pragma once

#include <chrono>
#include <optional>
#include <string_view>

namespace fumarole::account {

// When a refresh token runs out by its own `exp` claim; nothing for a token that is no JWT or names
// no time. The signature is Steam's to check.
std::optional<std::chrono::sys_seconds> refresh_token_expiry(std::string_view token);

} // namespace fumarole::account
