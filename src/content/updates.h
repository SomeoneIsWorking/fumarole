#pragma once

#include "content/install_store.h"
#include "kv/key_values.h"

#include <span>
#include <string>

namespace fumarole::content {

// Whether an install of `depots` is behind the public branch `app_info` (an "appinfo" node)
// names: a depot of the app it has whose public manifest is now another. Depots the app info does
// not list (another app's shared ones) and depots it lists with no public manifest are left out,
// so the check holds for a build of any OS, fumarole's install or the Steam client's.
bool behind(std::span<const InstalledDepot> depots, const kv::Node& app_info);

// The public branch's build id in `app_info`; empty when it names none.
std::string latest_build(const kv::Node& app_info);

} // namespace fumarole::content
