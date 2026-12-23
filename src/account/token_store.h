#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace fumarole::account {

struct StoredAccount {
    std::string account_name;
    std::uint64_t steam_id = 0;
    std::string refresh_token;
};

// The signed-in account's refresh token, kept in the user's config dir with mode 0600.
class TokenStore {
  public:
    explicit TokenStore(std::filesystem::path config_dir);

    std::optional<StoredAccount> load() const;
    // Stores a sign-in Steam has just accepted; the refusals of the one before are forgotten.
    void save(const StoredAccount& account) const;
    // When Steam first refused the stored sign-in since it last accepted it, kept beside it.
    std::optional<std::chrono::sys_seconds> refused_since() const;
    void save_refused_since(std::chrono::sys_seconds since) const;
    void clear_refused_since() const;
    const std::filesystem::path& path() const {
        return path_;
    }

  private:
    std::filesystem::path dir_;
    std::filesystem::path path_;
    std::filesystem::path refused_since_;
};

// The account as one JSON line, `{"account_name","steam_id","refresh_token"}` (the steam id as a
// decimal string): what `auth --export` prints and `auth --import` reads. A secret.
std::string account_json(const StoredAccount& account);
// The account `text` holds; throws without echoing it when it is not that JSON or lacks a name or
// a token.
StoredAccount account_from_json(std::string_view text);

} // namespace fumarole::account
