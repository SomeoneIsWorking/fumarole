#pragma once

#include <span>
#include <string_view>

namespace fumarole::steamclient {

// One vtable slot of a versioned Steamworks interface as a game's steam_api calls it.
struct SlotSpec {
    std::string_view method;
    // 4-byte stack words the method takes after `this` (x86 thiscall: the callee pops them),
    // counting the hidden return pointer of a struct return; -1 when only a 64-bit steam_api
    // showed the version: on x86 that slot's stub stops the game rather than guess the count.
    int words = 0;
    // Returns a struct (CSteamID, CGameID) through a hidden pointer, as MSVC does for methods.
    bool struct_return = false;
};

struct InterfaceSpec {
    // Flat-API family name ("ISteamApps") and the version string a game asks for.
    std::string_view family;
    std::string_view version;
    std::span<const SlotSpec> slots;
};

// The number a version string ends with.
constexpr int interface_version(const InterfaceSpec& spec) {
    int version = 0;
    for (const char character : spec.version) {
        if (character >= '0' && character <= '9') {
            version = version * 10 + (character - '0');
        }
    }
    return version;
}

} // namespace fumarole::steamclient
