#pragma once

#include "account/licences.h"
#include "kv/key_values.h"

#include <cstdint>
#include <string>
#include <vector>

namespace fumarole::content {

// Which build of an app to install: Steam's oslist, osarch and language values.
struct Platform {
    std::string os;
    std::string arch = "64";
    std::string language = account::kClientLanguage;
};

// The host OS in Steam's oslist spelling.
std::string host_os();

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
