// steamclient_out_size_check: calls GetQuota on every ISteamRemoteStorage version the way a game
// does and reports each that writes past the count its games have room for. Needs
// FUMAROLE_CONFIG_DIR and FUMAROLE_DATA_DIR on empty folders. Exit 0 when none does.
#include "steamclient/client.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace {

using fumarole::steamclient::Interface;
using GetQuota = bool(FUMAROLE_THISCALL*)(Interface*, void*, void*);

constexpr std::byte kUntouched{0xAA};
constexpr int kFirstWideVersion = 14;

std::size_t bytes_written(const std::array<std::byte, 16>& out) {
    return static_cast<std::size_t>(std::ranges::count_if(out, [](std::byte value) {
        return value != kUntouched;
    }));
}

int check(Interface* object) {
    int failed = 0;
    const auto& slots = object->spec->slots;
    const auto slot = std::ranges::find(slots, "GetQuota", &fumarole::steamclient::SlotSpec::method);
    if (slot != slots.end()) {
        std::array<std::byte, 16> total{};
        std::array<std::byte, 16> available{};
        total.fill(kUntouched);
        available.fill(kUntouched);
        void* const method = const_cast<void*>(object->vtable[slot - slots.begin()]);
        reinterpret_cast<GetQuota>(method)(object, total.data(), available.data());
        const std::size_t room = interface_version(*object->spec) < kFirstWideVersion ? 4 : 8;
        if (bytes_written(total) != room || bytes_written(available) != room) {
            std::fprintf(stderr, "%s: GetQuota wrote %zu and %zu bytes, a game has room for %zu\n",
                         object->spec->version.data(), bytes_written(total),
                         bytes_written(available), room);
            failed = 1;
        }
    }
    return failed;
}

} // namespace

int main() {
    fumarole::steamclient::Client client(fumarole::Config::from_environment());
    int checked = 0;
    int failed = 0;
    for (const auto* spec : fumarole::steamclient::known_interfaces()) {
        if (spec->family == "ISteamRemoteStorage") {
            failed += check(client.interface(spec->version));
            ++checked;
        }
    }
    std::printf("%d versions checked, %d failed\n", checked, failed);
    return checked > 0 && failed == 0 ? 0 : 1;
}
