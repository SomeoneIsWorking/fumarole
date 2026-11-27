#include "account/steam_login.h"

#include "crypto/symmetric.h"
#include "kv/key_values.h"

#include <lucent/content.h>
#include <lucent/log.h>

#include <zlib.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace fumarole::account {

namespace {

std::string read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

std::string to_lower(std::string_view text) {
    std::string out(text);
    std::ranges::transform(out, out.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return out;
}

// local.vdf keys a ConnectCache entry by the lower-case hex CRC32 of the lower-cased account name
// with "1" appended, as the desktop client does.
std::string connect_cache_key(const std::string& lower_name) {
    auto crc =
        static_cast<std::uint32_t>(::crc32(0L, reinterpret_cast<const Bytef*>(lower_name.data()),
                                           static_cast<uInt>(lower_name.size())));
    std::array<char, 16> hex{};
    std::snprintf(hex.data(), hex.size(), "%x1", crc);
    return std::string(hex.data());
}

std::vector<std::uint8_t> from_hex(std::string_view hex) {
    if (hex.size() % 2 != 0) {
        return {};
    }
    auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') {
            return c - '0';
        }
        if (c >= 'a' && c <= 'f') {
            return c - 'a' + 10;
        }
        if (c >= 'A' && c <= 'F') {
            return c - 'A' + 10;
        }
        return -1;
    };
    std::vector<std::uint8_t> bytes(hex.size() / 2);
    for (size_t i = 0; i < bytes.size(); ++i) {
        int hi = nibble(hex[2 * i]);
        int lo = nibble(hex[2 * i + 1]);
        if (hi < 0 || lo < 0) {
            return {};
        }
        bytes[i] = static_cast<std::uint8_t>((hi << 4) | lo);
    }
    return bytes;
}

// The ConnectCache value is Steam's symmetric scheme keyed by SHA256(lower name).
std::string decrypt_token(const std::string& lower_name, std::span<const std::uint8_t> blob) {
    lucent::content::Sha256 key = lucent::content::sha256(
        std::as_bytes(std::span<const char>(lower_name.data(), lower_name.size())));
    try {
        std::vector<std::uint8_t> plain = crypto::symmetric_decrypt(blob, key);
        return std::string(plain.begin(), plain.end());
    } catch (const std::exception& failure) {
        throw std::runtime_error(
            std::string("steam-login: cannot decrypt the saved login token: ") + failure.what());
    }
}

/// The account to sign in as: of the saved accounts whose token `cache` holds, the one marked most
/// recent, else the only one.
std::string account_with_token(const kv::Node& login_users, const kv::Node* cache) {
    const kv::Node* users = login_users.find("users");
    if (users == nullptr || users->children.empty()) {
        throw std::runtime_error("steam-login: no accounts in loginusers.vdf");
    }
    std::vector<std::string> names;
    for (const kv::Node& user : users->children) {
        const std::string name = to_lower(std::string(user.text("AccountName")));
        const kv::Node* entry = cache == nullptr ? nullptr : cache->find(connect_cache_key(name));
        if (name.empty() || entry == nullptr || entry->value.empty()) {
            continue;
        }
        if (user.text("MostRecent") == "1") {
            return name;
        }
        names.push_back(name);
    }
    if (names.size() == 1) {
        return names.front();
    }
    if (names.empty()) {
        throw std::runtime_error(
            "steam-login: the desktop client has no saved token for any account (enable "
            "\"Remember my password\" and sign in once), or sign in by QR");
    }
    throw std::runtime_error(
        "steam-login: several saved accounts have a token and none is marked most recent; sign "
        "in by QR");
}

} // namespace

SteamLogin::SteamLogin(std::vector<std::filesystem::path> steam_roots)
    : roots_(std::move(steam_roots)) {
}

StoredAccount SteamLogin::run() const {
    for (const std::filesystem::path& root : roots_) {
        std::filesystem::path login_path = root / "config" / "loginusers.vdf";
        std::filesystem::path local_path = root / "local.vdf";
        if (!std::filesystem::exists(login_path) || !std::filesystem::exists(local_path)) {
            continue;
        }

        kv::Node login_users = kv::parse_text(read_file(login_path));
        kv::Node local = kv::parse_text(read_file(local_path));
        const kv::Node* cache =
            local.path("MachineUserConfigStore/Software/Valve/Steam/ConnectCache");
        const std::string lower_name = account_with_token(login_users, cache);
        const kv::Node* entry = cache->find(connect_cache_key(lower_name));

        std::vector<std::uint8_t> blob = from_hex(entry->value);
        if (blob.empty()) {
            throw std::runtime_error("steam-login: saved login token is not valid hex");
        }

        StoredAccount account;
        account.account_name = lower_name;
        account.refresh_token = decrypt_token(lower_name, blob);
        if (account.refresh_token.empty()) {
            throw std::runtime_error("steam-login: recovered an empty token; sign in by QR");
        }
        lucent::info("auth", "found the desktop client's saved login");
        return account;
    }
    throw std::runtime_error(
        "steam-login: no desktop Steam client install found on this machine; sign in by QR");
}

} // namespace fumarole::account
