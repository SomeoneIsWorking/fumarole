#pragma once

#include "account/licences.h"

#include <cstdint>
#include <string>
#include <vector>

namespace fumarole::account {

struct Dlc {
    std::uint32_t app_id = 0;
    std::string name;
    // Released on the store (`common/releasestate` "released").
    bool available = false;
    bool owned = false;
};

// An app's DLC as its PICS app info (`app`) lists them (`extended/listofdlc`), each with its own
// app info's name and release state and whether the account's licences grant it. A listed DLC Steam
// returns no app info for is left out.
std::vector<Dlc> app_dlc(ProductInfo& product_info, const kv::Node& app, const Licences& licences);

} // namespace fumarole::account
