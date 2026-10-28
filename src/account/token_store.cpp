#include "account/token_store.h"

#include "fs/atomic_file.h"

#include <fstream>
#include <sstream>
#include <stdexcept>

namespace fumarole::account {

TokenStore::TokenStore(std::filesystem::path config_dir)
    : dir_(std::move(config_dir)), path_(dir_ / "account") {
}

std::optional<StoredAccount> TokenStore::load() const {
    std::ifstream in(path_);
    if (!in) {
        return std::nullopt;
    }
    StoredAccount account;
    std::string line;
    while (std::getline(in, line)) {
        size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string key = line.substr(0, eq);
        std::string value = line.substr(eq + 1);
        if (key == "account_name") {
            account.account_name = value;
        } else if (key == "steam_id") {
            account.steam_id = std::stoull(value);
        } else if (key == "refresh_token") {
            account.refresh_token = value;
        }
    }
    if (account.account_name.empty() || account.refresh_token.empty()) {
        throw std::runtime_error(path_.string() + " is incomplete; sign in again");
    }
    return account;
}

void TokenStore::save(const StoredAccount& account) const {
    std::filesystem::create_directories(dir_);
    std::filesystem::permissions(dir_, std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace);
    std::ostringstream text;
    text << "account_name=" << account.account_name << '\n'
         << "steam_id=" << account.steam_id << '\n'
         << "refresh_token=" << account.refresh_token << '\n';
    fs::write_file_atomically(path_, text.str(), fs::kPrivateFile);
}

} // namespace fumarole::account
