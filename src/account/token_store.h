#pragma once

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
    // Steam accepted this sign-in before: only one it accepted is stored.
    bool accepted = false;
};

// The signed-in account's refresh token, kept in the user's config dir with mode 0600.
class TokenStore {
  public:
    explicit TokenStore(std::filesystem::path config_dir);

    std::optional<StoredAccount> load() const;
    void save(const StoredAccount& account) const;
    const std::filesystem::path& path() const {
        return path_;
    }

  private:
    std::filesystem::path dir_;
    std::filesystem::path path_;
};

// The account as one JSON line, `{"account_name","steam_id","refresh_token"}` (the steam id as a
// decimal string): what `auth --export` prints and `auth --import` reads. A secret.
std::string account_json(const StoredAccount& account);
// The account `text` holds; throws without echoing it when it is not that JSON or lacks a name or
// a token.
StoredAccount account_from_json(std::string_view text);

} // namespace fumarole::account
