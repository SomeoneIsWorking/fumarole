#include "account/steam_login.h"

#include "kv/key_values.h"

#include <lucent/content.h>
#include <lucent/log.h>

#include <openssl/evp.h>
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

std::vector<std::uint8_t> aes_decrypt(const EVP_CIPHER* cipher, std::span<const std::uint8_t> input,
                                      const lucent::content::Sha256& key,
                                      std::span<const std::uint8_t> iv, bool padding) {
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (ctx == nullptr) {
        throw std::runtime_error("steam-login: EVP_CIPHER_CTX_new failed");
    }
    std::vector<std::uint8_t> out(input.size() + EVP_MAX_BLOCK_LENGTH);
    int len = 0;
    int total = 0;
    bool ok =
        EVP_DecryptInit_ex(ctx, cipher, nullptr, key.data(), iv.data()) == 1 &&
        EVP_CIPHER_CTX_set_padding(ctx, padding ? 1 : 0) == 1 &&
        EVP_DecryptUpdate(ctx, out.data(), &len, input.data(), static_cast<int>(input.size())) == 1;
    total = len;
    ok = ok && EVP_DecryptFinal_ex(ctx, out.data() + total, &len) == 1;
    total += len;
    EVP_CIPHER_CTX_free(ctx);
    if (!ok) {
        throw std::runtime_error("steam-login: cannot decrypt the saved login token");
    }
    out.resize(static_cast<size_t>(total));
    return out;
}

// SteamKit CryptoHelper.SymmetricDecrypt: the first 16 bytes are the IV encrypted with AES-256-ECB
// (no padding), the rest is the plaintext under AES-256-CBC (PKCS7). The key is SHA256(lower name).
std::string decrypt_token(const std::string& lower_name, std::span<const std::uint8_t> blob) {
    if (blob.size() <= 16 || (blob.size() - 16) % 16 != 0) {
        throw std::runtime_error("steam-login: saved login token is malformed");
    }
    lucent::content::Sha256 key = lucent::content::sha256(
        std::as_bytes(std::span<const char>(lower_name.data(), lower_name.size())));
    std::vector<std::uint8_t> iv =
        aes_decrypt(EVP_aes_256_ecb(), blob.subspan(0, 16), key, {}, false);
    std::vector<std::uint8_t> plain =
        aes_decrypt(EVP_aes_256_cbc(), blob.subspan(16), key, iv, true);
    return std::string(plain.begin(), plain.end());
}

std::string most_recent_account(const kv::Node& login_users) {
    const kv::Node* users = login_users.find("users");
    if (users == nullptr || users->children.empty()) {
        throw std::runtime_error("steam-login: no accounts in loginusers.vdf");
    }
    std::vector<std::string> names;
    for (const kv::Node& user : users->children) {
        std::string_view name = user.text("AccountName");
        if (name.empty()) {
            continue;
        }
        if (user.text("MostRecent") == "1") {
            return std::string(name);
        }
        names.emplace_back(name);
    }
    if (names.size() == 1) {
        return names.front();
    }
    if (names.empty()) {
        throw std::runtime_error("steam-login: no usable account in loginusers.vdf");
    }
    throw std::runtime_error(
        "steam-login: several saved accounts and none marked most recent; sign in by QR");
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
        std::string lower_name = to_lower(most_recent_account(login_users));

        kv::Node local = kv::parse_text(read_file(local_path));
        const kv::Node* cache =
            local.path("MachineUserConfigStore/Software/Valve/Steam/ConnectCache");
        const kv::Node* entry =
            cache == nullptr ? nullptr : cache->find(connect_cache_key(lower_name));
        if (entry == nullptr || entry->value.empty()) {
            throw std::runtime_error(
                "steam-login: the desktop client has no saved token for the most recent account "
                "(enable \"Remember my password\" and sign in once), or sign in by QR");
        }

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
        lucent::info("auth", "found saved login for the most recent account");
        return account;
    }
    throw std::runtime_error(
        "steam-login: no desktop Steam client install found on this machine; sign in by QR");
}

} // namespace fumarole::account
