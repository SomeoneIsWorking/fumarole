#pragma once

#include <span>
#include <string_view>

namespace fumarole::steamclient {

// One vtable slot of a versioned Steamworks interface as a game's steam_api calls it.
struct SlotSpec {
    std::string_view method;
    // 4-byte stack words the method takes after `this` (x86 thiscall: the callee pops them),
    // counting the hidden return pointer of a struct return; -1 when only a 64-bit steam_api
    // showed the version, which then serves x64 games only.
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

} // namespace fumarole::steamclient
