#include "crypto/hex.h"

namespace fumarole::crypto {

namespace {

constexpr std::string_view kHexDigits = "0123456789abcdef";

} // namespace

std::string to_hex(std::string_view digest) {
    std::string hex;
    hex.reserve(digest.size() * 2);
    for (char c : digest) {
        auto byte = static_cast<unsigned char>(c);
        hex.push_back(kHexDigits[byte >> 4U]);
        hex.push_back(kHexDigits[byte & 0xFU]);
    }
    return hex;
}

} // namespace fumarole::crypto
