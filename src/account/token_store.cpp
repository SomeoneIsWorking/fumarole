#include "account/token_store.h"

#include "fs/atomic_file.h"

#include <lucent/json.h>
#include <lucent/text.h>

#include <charconv>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace fumarole::account {

TokenStore::TokenStore(std::filesystem::path config_dir)
    : dir_(std::move(config_dir)), path_(dir_ / "account"), refused_since_(dir_ / "refused-since") {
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
    clear_refused_since();
}

std::optional<std::chrono::sys_seconds> TokenStore::refused_since() const {
    std::ifstream in(refused_since_);
    std::int64_t seconds = 0;
    if (!(in >> seconds)) {
        return std::nullopt;
    }
    return std::chrono::sys_seconds(std::chrono::seconds(seconds));
}

void TokenStore::save_refused_since(std::chrono::sys_seconds since) const {
    fs::write_file_atomically(
        refused_since_, std::to_string(since.time_since_epoch().count()) + '\n', fs::kPrivateFile);
}

void TokenStore::clear_refused_since() const {
    std::filesystem::remove(refused_since_);
}

std::string account_json(const StoredAccount& account) {
    return "{\"account_name\":" + lucent::text::json_quote(account.account_name) +
           ",\"steam_id\":\"" + std::to_string(account.steam_id) +
           "\",\"refresh_token\":" + lucent::text::json_quote(account.refresh_token) + "}";
}

StoredAccount account_from_json(std::string_view text) {
    std::string error;
    const std::optional<lucent::json::Value> document = lucent::json::parse(text, error);
    const lucent::json::Value* name = document ? document->find("account_name") : nullptr;
    const lucent::json::Value* token = document ? document->find("refresh_token") : nullptr;
    const lucent::json::Value* id = document ? document->find("steam_id") : nullptr;
    if (name == nullptr || token == nullptr || name->string() == nullptr ||
        token->string() == nullptr || name->string()->empty() || token->string()->empty()) {
        throw std::runtime_error("the sign-in given is not an account `auth --export` printed");
    }
    StoredAccount account{*name->string(), 0, *token->string()};
    if (id != nullptr && id->string() != nullptr) {
        const std::string& digits = *id->string();
        auto [end, ec] =
            std::from_chars(digits.data(), digits.data() + digits.size(), account.steam_id);
        if (ec != std::errc() || end != digits.data() + digits.size()) {
            account.steam_id = 0;
        }
    }
    return account;
}

} // namespace fumarole::account
