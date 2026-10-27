#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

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
    void save(const StoredAccount& account) const;
    const std::filesystem::path& path() const {
        return path_;
    }

  private:
    std::filesystem::path dir_;
    std::filesystem::path path_;
};

} // namespace fumarole::account
