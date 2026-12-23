#include "account/refresh_token.h"

#include <lucent/json.h>

#include <cstdint>
#include <string>

namespace fumarole::account {

namespace {

constexpr std::string_view kBase64Url =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
constexpr unsigned kBitsPerDigit = 6;
constexpr unsigned kBitsPerByte = 8;

// Base64url without padding (RFC 7515), as a JWT's parts are written.
std::optional<std::string> base64url_decode(std::string_view encoded) {
    std::string out;
    std::uint32_t bits = 0;
    unsigned held = 0;
    for (const char digit : encoded) {
        const std::size_t value = kBase64Url.find(digit);
        if (value == std::string_view::npos) {
            return std::nullopt;
        }
        bits = (bits << kBitsPerDigit) | static_cast<std::uint32_t>(value);
        held += kBitsPerDigit;
        if (held >= kBitsPerByte) {
            held -= kBitsPerByte;
            out.push_back(static_cast<char>((bits >> held) & 0xFFU));
        }
    }
    return out;
}

} // namespace

std::optional<std::chrono::sys_seconds> refresh_token_expiry(std::string_view token) {
    const std::size_t first = token.find('.');
    const std::size_t second = first == std::string_view::npos ? first : token.find('.', first + 1);
    if (second == std::string_view::npos) {
        return std::nullopt;
    }
    const std::optional<std::string> claims =
        base64url_decode(token.substr(first + 1, second - first - 1));
    if (!claims) {
        return std::nullopt;
    }
    std::string error;
    const std::optional<lucent::json::Value> document = lucent::json::parse(*claims, error);
    const lucent::json::Value* expiry = document ? document->find("exp") : nullptr;
    const std::optional<std::int64_t> at = expiry != nullptr ? expiry->integer() : std::nullopt;
    if (!at) {
        return std::nullopt;
    }
    return std::chrono::sys_seconds(std::chrono::seconds(*at));
}

} // namespace fumarole::account
