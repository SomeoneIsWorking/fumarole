#pragma once

#include "account/licences.h"
#include "content/platform.h"
#include "kv/key_values.h"

#include <cstdint>
#include <string>
#include <vector>

namespace fumarole::content {

struct DepotChoice {
    std::uint32_t depot_id = 0;
    // App whose depot keys and manifest request codes cover this depot (depotfromapp, else the
    // app).
    std::uint32_t key_app_id = 0;
    std::uint64_t manifest_id = 0;
    std::uint64_t size = 0;
};

// The public-branch depots of `app_info` (an "appinfo" node) for `platform` that the account's
// licences grant, as Steam picks them: oslist, osarch and language must match when present;
// low-violence and shared-install depots are skipped.
std::vector<DepotChoice> select_depots(const kv::Node& app_info, const Platform& platform,
                                       const account::Licences& licences);

} // namespace fumarole::content
