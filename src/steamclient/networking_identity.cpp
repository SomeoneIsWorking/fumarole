#include "steamclient/networking_identity.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <format>
#include <string_view>

namespace fumarole::steamclient {

namespace {

// ESteamNetworkingIdentityType.
constexpr std::int32_t kInvalid = 0;
constexpr std::int32_t kIpAddress = 1;
constexpr std::int32_t kGenericString = 2;
constexpr std::int32_t kGenericBytes = 3;
constexpr std::int32_t kUnknownType = 4;
constexpr std::int32_t kSteamId = 16;
constexpr std::int32_t kXboxPairwiseId = 17;
constexpr std::int32_t kSonyPsn = 18;

constexpr std::size_t kIpv6Bytes = 16;
constexpr std::size_t kIpv6Groups = 8;
// An IPv4 address is held as ::ffff:a.b.c.d.
constexpr std::array<std::uint8_t, 12> kIpv4Mapped = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF};

std::string bounded(const std::uint8_t* data, std::size_t size) {
    const auto* text = reinterpret_cast<const char*>(data);
    return {text, strnlen(text, size)};
}

std::uint64_t u64_at(const std::uint8_t* data) {
    std::uint64_t value = 0;
    std::memcpy(&value, data, sizeof value);
    return value;
}

// SteamNetworkingIPAddr: 16 address bytes then a host-order port.
std::string ip_string(const std::uint8_t* data) {
    std::uint16_t port = 0;
    std::memcpy(&port, data + kIpv6Bytes, sizeof port);
    std::string address;
    bool v4 = std::memcmp(data, kIpv4Mapped.data(), kIpv4Mapped.size()) == 0;
    if (v4) {
        address = std::format("{}.{}.{}.{}", data[12], data[13], data[14], data[15]);
        return port != 0 ? std::format("{}:{}", address, port) : address;
    }
    // RFC 5952: the longest run of two or more zero groups becomes "::".
    std::array<unsigned, kIpv6Groups> groups{};
    for (std::size_t i = 0; i < kIpv6Groups; ++i) {
        groups[i] = (unsigned{data[2 * i]} << 8U) | data[2 * i + 1];
    }
    std::size_t best_start = kIpv6Groups;
    std::size_t best_length = 1;
    for (std::size_t i = 0; i < kIpv6Groups;) {
        std::size_t run = 0;
        while (i + run < kIpv6Groups && groups[i + run] == 0) {
            ++run;
        }
        if (run > best_length) {
            best_start = i;
            best_length = run;
        }
        i += run == 0 ? 1 : run;
    }
    for (std::size_t i = 0; i < kIpv6Groups; ++i) {
        if (i == best_start) {
            address += "::";
            i += best_length - 1;
            continue;
        }
        if (!address.empty() && !address.ends_with(':')) {
            address += ':';
        }
        address += std::format("{:x}", groups[i]);
    }
    return port != 0 ? std::format("[{}]:{}", address, port) : address;
}

} // namespace

std::string identity_string(const NetworkingIdentity* identity) {
    if (identity == nullptr) {
        return {};
    }
    const std::uint8_t* data = identity->data;
    switch (identity->type) {
    case kInvalid:
        return {};
    case kSteamId:
        return std::format("steamid:{}", u64_at(data));
    case kXboxPairwiseId:
        return "xboxpwid:" + bounded(data, sizeof identity->data);
    case kSonyPsn:
        return std::format("psn:{}", u64_at(data));
    case kIpAddress:
        return "ip:" + ip_string(data);
    case kGenericString:
        return "str:" + bounded(data, sizeof identity->data);
    case kGenericBytes: {
        std::string out = "gen:";
        auto size = static_cast<std::size_t>(std::clamp(identity->size, 0, 32));
        for (std::size_t i = 0; i < size; ++i) {
            out += std::format("{:02x}", data[i]);
        }
        return out;
    }
    case kUnknownType:
        return bounded(data, sizeof identity->data);
    default:
        return std::format("bad_type:{}", identity->type);
    }
}

std::string identity_kind(const NetworkingIdentity* identity) {
    std::string text = identity_string(identity);
    if (text.empty()) {
        return "none";
    }
    std::size_t colon = text.find(':');
    return colon == std::string::npos ? "raw" : text.substr(0, colon);
}

} // namespace fumarole::steamclient
