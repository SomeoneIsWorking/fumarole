#pragma once

#include "account/token_store.h"

#include <filesystem>
#include <vector>

namespace fumarole::account {

// Signs in by reusing the desktop Steam client's own saved login on this machine: the most-recent
// account in `config/loginusers.vdf` and its refresh token from `local.vdf`'s ConnectCache.
// Strictly read-only; it never starts, changes or signs out the desktop client. See
// docs/account.md.
class SteamLogin {
  public:
    explicit SteamLogin(std::vector<std::filesystem::path> steam_roots);

    // The recovered account name and refresh token. Throws if no saved login is present or its
    // token cannot be decrypted, in which case sign in by QR instead.
    StoredAccount run() const;

  private:
    std::vector<std::filesystem::path> roots_;
};

} // namespace fumarole::account
